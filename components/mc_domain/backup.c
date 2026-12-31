// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT

#include "backup.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "atomic_file.h"
#include "backup_codec.h"
#include "channels.h"
#include "contacts.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "history.h"   // history_is_ready
#include "identity.h"  // identity_export_seed / identity_import_seed
#include "mc_seal.h"
#include "nvs.h"
#include "settings_nvs.h"  // lora_cfg, gps_*, save_lora_to_nvs, save_gps_coords

#define BACKUP_DIR  "/sd/meshcore"
#define BACKUP_PATH "/sd/meshcore/backup.bin"

static const char* TAG = "backup";

// While true, backup_write() is a no-op. Held during a multi-item restore so we
// don't rewrite the file once per per-item NVS save (channels_add_with_secret /
// contact_ensure each call channels_save_nvs / contacts_save).
static bool s_suspend_write = false;

#define KEY_NS     "mc_bkp"
#define SEALED_MAX (BACKUP_MAX_BYTES + MC_SEAL_OVERHEAD)
// Stored in every file, so it can be raised later without breaking old backups.
#define KDF_ITER   100000u

// Derived once when the passphrase is set, so automatic writes need no input.
// The passphrase itself is never stored.
typedef struct {
    uint8_t  key[MC_SEAL_KEY_LEN];
    uint8_t  salt[MC_SEAL_SALT_LEN];
    uint32_t iter;
} seal_key_t;

static SemaphoreHandle_t s_lock = NULL;  // backup_write runs on RX and UI tasks

static void lock(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();  // first call is at boot
    xSemaphoreTake(s_lock, portMAX_DELAY);
}
static void unlock(void) {
    xSemaphoreGive(s_lock);
}

static bool load_key(seal_key_t* k) {
    nvs_handle_t h;
    if (nvs_open(KEY_NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = sizeof(*k);
    bool   ok  = nvs_get_blob(h, "seal", k, &len) == ESP_OK && len == sizeof(*k);
    nvs_close(h);
    return ok;
}

static bool store_key(const seal_key_t* k) {
    nvs_handle_t h;
    if (nvs_open(KEY_NS, NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, "seal", k, sizeof(*k)) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

static bool derive_key(const char* pass, seal_key_t* k) {
    TickType_t t0 = xTaskGetTickCount();
    bool       ok = mc_pbkdf2_sha256((const uint8_t*)pass, strlen(pass), k->salt, sizeof(k->salt), k->iter, k->key);
    ESP_LOGI(TAG, "key derivation: %u iterations, %u ms", (unsigned)k->iter,
             (unsigned)((xTaskGetTickCount() - t0) * portTICK_PERIOD_MS));
    return ok;
}

// Read a whole file into a PSRAM buffer the caller frees. Returns NULL if the
// file is missing or empty.
static uint8_t* slurp(const char* path, size_t* n) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t* buf = heap_caps_malloc(SEALED_MAX, MALLOC_CAP_SPIRAM);
    *n           = buf ? fread(buf, 1, SEALED_MAX, f) : 0;
    fclose(f);
    if (buf && *n == 0) {
        heap_caps_free(buf);
        buf = NULL;
    }
    return buf;
}

// Sealed, and not with the key we hold. Such a file may be the only copy of the
// identity, so it must never be overwritten or removed.
static bool is_locked(const char* path) {
    size_t   n   = 0;
    uint8_t* buf = slurp(path, &n);
    if (!buf) return false;
    bool locked = false;
    if (mc_seal_read_header(buf, n, NULL, NULL)) {
        seal_key_t k;
        uint8_t*   plain = heap_caps_malloc(BACKUP_MAX_BYTES, MALLOC_CAP_SPIRAM);
        locked           = !plain || !load_key(&k) || !mc_unseal(k.key, buf, n, plain, BACKUP_MAX_BYTES, NULL);
        heap_caps_free(plain);
    }
    heap_caps_free(buf);
    return locked;
}

// Build a codec snapshot from the live tables. Skips Public (slot 0) and any
// inactive channel slot.
static void snapshot(backup_data_t* d) {
    memset(d, 0, sizeof(*d));
    for (int i = 1; i < channel_count && i < CHANNELS_MAX; i++) {
        if (!channels[i].active) continue;
        if (d->n_channels >= BACKUP_MAX_CHANNELS) break;
        backup_channel_t* c = &d->channels[d->n_channels++];
        strncpy(c->name, channels[i].name, BACKUP_CH_NAME_LEN - 1);
        memcpy(c->secret, channels[i].secret, BACKUP_SECRET_LEN);
    }
    for (int i = 0; i < contact_count && i < MAX_CONTACTS; i++) {
        if (d->n_contacts >= BACKUP_MAX_CONTACTS) break;
        backup_contact_t* c = &d->contacts[d->n_contacts++];
        memcpy(c->pub, contacts[i].pub_key, BACKUP_PUB_LEN);
        strncpy(c->alias, contacts[i].alias, BACKUP_ALIAS_LEN - 1);
        c->role = contacts[i].role;
    }

    // v2 tail: identity seed (so the node keeps its key across an NVS wipe),
    // radio config (opaque lora_cfg — restored only if the size still matches,
    // so a struct-layout change can never apply garbage), and saved GPS coords.
    if (identity_export_seed(d->identity_seed)) d->have_identity = 1;
    if (sizeof(lora_cfg) <= BACKUP_RADIO_MAX) {
        memcpy(d->radio, &lora_cfg, sizeof(lora_cfg));
        d->radio_len = (uint8_t)sizeof(lora_cfg);
    }
    d->have_history_key = history_export_key(d->history_key) ? 1 : 0;
    d->lat_e6           = gps_lat_e6;
    d->lon_e6           = gps_lon_e6;
    d->have_location    = gps_position_valid ? 1 : 0;
}

// BACKUP_MAX_BYTES is ~3 KB after the 40-contact / 19-channel bump. Keep this
// encode/decode scratch off the stack (PSRAM): write_file runs via backup_write
// on the LoRa RX task (contact auto-add) where stack is already deep.
// With a passphrase set the file is sealed. Without one it is plain and never
// carries the identity seed.
static bool write_file(const char* path, backup_data_t* d) {
    seal_key_t k;
    bool       sealed = load_key(&k);
    if (!sealed) {
        d->have_identity    = 0;
        d->have_history_key = 0;
        memset(d->identity_seed, 0, sizeof(d->identity_seed));
        memset(d->history_key, 0, sizeof(d->history_key));
    }
    uint8_t* plain = heap_caps_malloc(BACKUP_MAX_BYTES, MALLOC_CAP_SPIRAM);
    uint8_t* out   = heap_caps_malloc(SEALED_MAX, MALLOC_CAP_SPIRAM);
    size_t   n     = plain && out ? backup_encode(d, plain, BACKUP_MAX_BYTES) : 0;
    bool     ok    = false;
    if (n) {
        const uint8_t* data = plain;
        if (sealed) {
            uint8_t nonce[MC_SEAL_NONCE_LEN];
            esp_fill_random(nonce, sizeof(nonce));
            n    = mc_seal(k.key, k.iter, k.salt, nonce, plain, n, out, SEALED_MAX);
            data = out;
        }
        mkdir(BACKUP_DIR, 0775);  // ignores EEXIST
        ok = n && atomic_write_file(path, data, n);
    }
    heap_caps_free(plain);
    heap_caps_free(out);
    return ok;
}

static bool write_mirror(void) {
    if (is_locked(BACKUP_PATH)) {
        ESP_LOGW(TAG, "encrypted backup not restored yet, leaving it untouched");
        return false;
    }
    // Snapshot on the heap too: backup_data_t is ~3.4 KB and this path runs on
    // the RX task, so a stack copy plus write_file's buffer would risk overflow.
    backup_data_t* d = heap_caps_malloc(sizeof(*d), MALLOC_CAP_SPIRAM);
    if (!d) return false;
    snapshot(d);
    bool ok = write_file(BACKUP_PATH, d);
    if (ok) ESP_LOGI(TAG, "mirror updated: %d channel(s), %d contact(s)", d->n_channels, d->n_contacts);
    heap_caps_free(d);
    return ok;
}

bool backup_has_passphrase(void) {
    seal_key_t k;
    return load_key(&k);
}

bool backup_write(void) {
    if (!history_is_ready() || s_suspend_write) return false;
    lock();
    bool ok = write_mirror();
    unlock();
    return ok;
}

backup_pass_result_t backup_set_passphrase(const char* pass) {
    if (!history_is_ready()) return BACKUP_PASS_FAILED;
    if (strlen(pass) < BACKUP_PASS_MIN) return BACKUP_PASS_TOO_SHORT;
    lock();
    backup_pass_result_t res = BACKUP_PASS_LOCKED;
    if (!is_locked(BACKUP_PATH)) {
        seal_key_t k = {.iter = KDF_ITER};
        esp_fill_random(k.salt, sizeof(k.salt));
        res = derive_key(pass, &k) && store_key(&k) && write_mirror() ? BACKUP_PASS_OK : BACKUP_PASS_FAILED;
    }
    unlock();
    return res;
}

// Decode a plain or sealed backup. A sealed one needs `k`.
// Returns 0, -1 (missing or corrupt) or BACKUP_LOCKED (wrong or no key).
static int read_path(const char* path, const seal_key_t* k, backup_data_t* out) {
    size_t   n   = 0;
    uint8_t* buf = slurp(path, &n);
    if (!buf) return -1;
    int rc = -1;
    if (mc_seal_read_header(buf, n, NULL, NULL)) {
        uint8_t* plain = heap_caps_malloc(BACKUP_MAX_BYTES, MALLOC_CAP_SPIRAM);
        size_t   m     = 0;
        if (plain && k && mc_unseal(k->key, buf, n, plain, BACKUP_MAX_BYTES, &m))
            rc = backup_decode(plain, m, out) == BACKUP_OK ? 0 : -1;
        else if (plain)
            rc = BACKUP_LOCKED;
        heap_caps_free(plain);
    } else if (backup_decode(buf, n, out) == BACKUP_OK) {
        rc = 0;
    }
    heap_caps_free(buf);
    return rc;
}

// Newest /sd/meshcore/backup-<unix>.bin (the timestamped copies factory reset
// leaves behind). Fills out+path, returns its size, or -1 if none.
static long newest_snapshot(char* out, size_t cap) {
    DIR* dir = opendir(BACKUP_DIR);
    if (!dir) return -1;
    char           best[300] = {0};
    long           best_sz   = -1;
    time_t         best_mt   = 0;
    struct dirent* e;
    while ((e = readdir(dir)) != NULL) {
        if (strncmp(e->d_name, "backup-", 7) != 0) continue;
        size_t L = strlen(e->d_name);
        if (L < 5 || L > 64 || strcmp(e->d_name + L - 4, ".bin") != 0) continue;
        char p[300];  // sized for BACKUP_DIR + '/' + a full dirent name (keeps -Wformat-truncation happy)
        snprintf(p, sizeof(p), "%s/%s", BACKUP_DIR, e->d_name);
        struct stat st;
        if (stat(p, &st) != 0) continue;
        if (best[0] == 0 || st.st_mtime >= best_mt) {
            best_mt = st.st_mtime;
            best_sz = (long)st.st_size;
            strncpy(best, p, sizeof(best) - 1);
        }
    }
    closedir(dir);
    if (best[0] == 0) return -1;
    if (out && cap) {
        strncpy(out, best, cap - 1);
        out[cap - 1] = '\0';
    }
    return best_sz;
}

bool backup_exists(void) {
    struct stat st;
    if (stat(BACKUP_PATH, &st) == 0 && st.st_size > 0) return true;
    return newest_snapshot(NULL, 0) > 0;  // a post-factory-reset snapshot still counts
}

long backup_file_size(void) {
    struct stat st;
    if (stat(BACKUP_PATH, &st) == 0 && st.st_size > 0) return (long)st.st_size;
    return newest_snapshot(NULL, 0);  // -1 if none
}

long backup_file_mtime(void) {
    struct stat st;
    if (stat(BACKUP_PATH, &st) == 0 && st.st_size > 0) return (long)st.st_mtime;
    char snap[300];
    if (newest_snapshot(snap, sizeof(snap)) > 0 && stat(snap, &st) == 0) return (long)st.st_mtime;
    return -1;
}

// The canonical mirror, or for a manual restore the newest timestamped
// snapshot (e.g. after a factory reset, which removes the canonical mirror).
// Boot auto-restore stays canonical-only so a reset is never silently undone.
static bool restore_source(bool force, char* out, size_t cap) {
    struct stat st;
    if (stat(BACKUP_PATH, &st) == 0 && st.st_size > 0) {
        snprintf(out, cap, "%s", BACKUP_PATH);
        return true;
    }
    return force && newest_snapshot(out, cap) > 0;
}

static int apply(const backup_data_t* d, bool force);

int backup_restore(bool force) {
    if (!history_is_ready()) return -1;
    char path[80];
    if (!restore_source(force, path, sizeof(path))) return -1;
    seal_key_t    k;
    bool          have_key = load_key(&k);
    backup_data_t d;
    int           rc = read_path(path, have_key ? &k : NULL, &d);
    return rc ? rc : apply(&d, force);
}

int backup_restore_passphrase(const char* pass) {
    if (!history_is_ready()) return -1;
    char path[80];
    if (!restore_source(true, path, sizeof(path))) return -1;
    size_t   n   = 0;
    uint8_t* buf = slurp(path, &n);
    if (!buf) return -1;
    seal_key_t k;
    bool       sealed = mc_seal_read_header(buf, n, &k.iter, k.salt);
    heap_caps_free(buf);
    if (!sealed || !derive_key(pass, &k)) return -1;
    backup_data_t d;
    int           rc = read_path(path, &k, &d);
    if (rc) return rc;
    if (!store_key(&k)) return -1;
    return apply(&d, true);
}

static int apply(const backup_data_t* d, bool force) {
    // Auto path: only restore into an apparently-wiped NVS so we never
    // resurrect channels/contacts the user deliberately removed (those deletes
    // already rewrote the mirror to match).
    if (!force) {
        bool wiped = (channel_count <= 1) && (contact_count == 0);
        if (!wiped) return 0;
        if (d->n_channels == 0 && d->n_contacts == 0) return 0;
    }

    int applied     = 0;
    s_suspend_write = true;  // per-item NVS saves must not thrash the file
    for (int i = 0; i < d->n_channels; i++) {
        if (channels_add_with_secret(d->channels[i].name, d->channels[i].secret) >= 0) applied++;
    }
    for (int i = 0; i < d->n_contacts; i++) {
        if (contact_ensure(d->contacts[i].pub, d->contacts[i].alias, d->contacts[i].role) == 1) applied++;
    }
    s_suspend_write = false;

    // v2 tail: restore identity, radio config and GPS coords when present.
    if (d->have_identity) {
        if (identity_import_seed(d->identity_seed)) {
            history_rekey(node_prv_key);
            applied++;
        }
    }
    if (d->have_history_key) {
        if (history_import_key(d->history_key)) applied++;
    }
    if (d->radio_len == sizeof(lora_cfg)) {
        memcpy(&lora_cfg, d->radio, sizeof(lora_cfg));
        save_lora_to_nvs();
        applied++;
    }
    if (d->have_location) {
        gps_lat_e6         = d->lat_e6;
        gps_lon_e6         = d->lon_e6;
        gps_position_valid = true;
        save_gps_coords();
        applied++;
    }

    ESP_LOGI(TAG, "restore(force=%d): %d item(s) applied", (int)force, applied);
    return applied;
}

bool backup_factory_reset(void) {
    if (!history_is_ready()) return false;

    // 1. Timestamped safety copy the user can restore from by hand.
    backup_data_t d;
    snapshot(&d);
    char ts_path[64];
    snprintf(ts_path, sizeof(ts_path), "%s/backup-%lu.bin", BACKUP_DIR, (unsigned long)time(NULL));
    // A backup we cannot open is moved aside instead of being replaced. If that
    // fails, stop: step 3 would remove the only copy.
    lock();
    bool kept = true;
    if (is_locked(BACKUP_PATH))
        kept = rename(BACKUP_PATH, ts_path) == 0;
    else
        write_file(ts_path, &d);
    unlock();
    if (!kept) return false;

    // 2. Clear all user channels + contacts from NVS. Suspend the mirror write
    //    so the canonical file isn't recreated between the clear and the remove.
    s_suspend_write = true;
    for (int i = CHANNELS_MAX - 1; i >= 1; i--) {
        if (channels[i].active) channels_remove(i);
    }
    contact_count = 0;
    memset(contacts, 0, sizeof(contact_t) * MAX_CONTACTS);
    memset(contact_unread, 0, sizeof(int) * MAX_CONTACTS);
    contacts_save();
    s_suspend_write = false;

    // 3. Drop the canonical mirror so the next boot's auto-restore stays quiet.
    remove(BACKUP_PATH);
    // 4. Cap the accumulation of safety copies.
    backup_prune_snapshots(5);
    ESP_LOGW(TAG, "factory reset done; safety copy at %s", ts_path);
    return true;
}

void backup_prune_snapshots(int keep) {
    if (!history_is_ready() || keep < 0) return;
    DIR* dir = opendir(BACKUP_DIR);
    if (!dir) return;
    typedef struct {
        char   name[64];
        time_t mt;
    } snap_t;
    snap_t         snaps[32];
    int            cnt = 0;
    struct dirent* e;
    while ((e = readdir(dir)) != NULL && cnt < 32) {
        if (strncmp(e->d_name, "backup-", 7) != 0) continue;
        size_t L = strlen(e->d_name);
        if (L < 12 || L > 60 || strcmp(e->d_name + L - 4, ".bin") != 0) continue;
        char p[300];  // BACKUP_DIR + '/' + a full dirent name (keeps -Wformat-truncation happy)
        snprintf(p, sizeof(p), "%s/%s", BACKUP_DIR, e->d_name);
        struct stat st;
        if (stat(p, &st) != 0) continue;
        strncpy(snaps[cnt].name, e->d_name, sizeof(snaps[cnt].name) - 1);
        snaps[cnt].name[sizeof(snaps[cnt].name) - 1] = '\0';
        snaps[cnt].mt                                = st.st_mtime;
        cnt++;
    }
    closedir(dir);
    for (int i = 0; i < cnt; i++)  // selection sort by mtime desc (cnt is tiny)
        for (int j = i + 1; j < cnt; j++)
            if (snaps[j].mt > snaps[i].mt) {
                snap_t t = snaps[i];
                snaps[i] = snaps[j];
                snaps[j] = t;
            }
    for (int i = keep; i < cnt; i++) {
        char p[300];
        snprintf(p, sizeof(p), "%s/%s", BACKUP_DIR, snaps[i].name);
        remove(p);
        ESP_LOGI(TAG, "pruned old snapshot %s", snaps[i].name);
    }
}
