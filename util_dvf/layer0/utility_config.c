/******************************************************************************
- Filename:    utility_config.c
- Author:      <michkochris@gmail.com>
- Date:        2026-12-19
- Description: Layer 0 pure C89 key=value configuration loader, upper-layer
               inheritance overlay, repo path resolver, and "/" live-root latch.
- LICENSE:     GPLv3
 ******************************************************************************/

#include "utility_config.h"
#include <ctype.h>
#include <limits.h>

static void cfg_copy_str(char *dst, size_t dst_sz, const char *src) {
    size_t len;
    if (!dst || dst_sz == 0) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    len = strlen(src);
    if (len >= dst_sz) {
        len = dst_sz - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static int cfg_join_path(char *dst, size_t dst_sz, const char *base, const char *leaf) {
    size_t blen;
    size_t llen;
    int need_slash;

    if (!dst || dst_sz == 0 || !base || !leaf) {
        return -1;
    }
    blen = strlen(base);
    while (blen > 1 && base[blen - 1] == '/') {
        blen--;
    }
    llen = strlen(leaf);
    need_slash = (blen > 0 && base[blen - 1] != '/') ? 1 : 0;
    if (blen + (size_t)need_slash + llen + 1 > dst_sz) {
        return -1;
    }
    memcpy(dst, base, blen);
    if (need_slash) {
        dst[blen] = '/';
        memcpy(dst + blen + 1, leaf, llen);
        dst[blen + 1 + llen] = '\0';
    } else {
        memcpy(dst + blen, leaf, llen);
        dst[blen + llen] = '\0';
    }
    return 0;
}

static char *cfg_trim_inplace(char *s) {
    char *end;
    if (!s) {
        return s;
    }
    while (*s != '\0' && isspace((unsigned char)*s)) {
        s++;
    }
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';
    return s;
}

static char *cfg_unquote_inplace(char *s) {
    size_t len;
    if (!s) {
        return s;
    }
    len = strlen(s);
    if (len >= 2 && ((s[0] == '"' && s[len - 1] == '"') ||
                     (s[0] == '\'' && s[len - 1] == '\''))) {
        s[len - 1] = '\0';
        return s + 1;
    }
    return s;
}

static int cfg_parse_bool(const char *val, int *out_bool) {
    if (!val || !out_bool) {
        return -1;
    }
    if (strcmp(val, "1") == 0 || strcmp(val, "true") == 0 ||
        strcmp(val, "TRUE") == 0 || strcmp(val, "yes") == 0 ||
        strcmp(val, "YES") == 0 || strcmp(val, "on") == 0) {
        *out_bool = 1;
        return 0;
    }
    if (strcmp(val, "0") == 0 || strcmp(val, "false") == 0 ||
        strcmp(val, "FALSE") == 0 || strcmp(val, "no") == 0 ||
        strcmp(val, "NO") == 0 || strcmp(val, "off") == 0) {
        *out_bool = 0;
        return 0;
    }
    return -1;
}

static int cfg_parse_int(const char *val, int min_v, int max_v, int *out_v) {
    char *endp = NULL;
    long parsed;

    if (!val || val[0] == '\0' || !out_v) {
        return -1;
    }
    errno = 0;
    parsed = strtol(val, &endp, 10);
    if (errno != 0 || endp == val || *endp != '\0') {
        return -1;
    }
    if (parsed < (long)min_v || parsed > (long)max_v) {
        return -1;
    }
    *out_v = (int)parsed;
    return 0;
}

static int cfg_check_safe_path_value(const char *val) {
    if (!val || val[0] == '\0') {
        return -1;
    }
    if (strlen(val) >= UTILITY_CFG_PATH_MAX) {
        return -1;
    }
    return 0;
}

/*
 * Lexically normalize a POSIX path without requiring it to exist on disk.
 * Used as fallback if realpath() fails (e.g. sysroot not yet created).
 */
static int cfg_normalize_path_lexical(const char *in_path, char *out_buf, size_t out_sz) {
    char tmp[UTILITY_CFG_PATH_MAX];
    const char *seg_starts[256];
    size_t seg_lens[256];
    size_t depth = 0;
    size_t pos = 0;
    const char *p;
    size_t i;
    int is_abs;

    if (!in_path || in_path[0] == '\0' || !out_buf || out_sz < 2) {
        return -1;
    }
    is_abs = (in_path[0] == '/');
    p = in_path;

    while (*p != '\0') {
        const char *start;
        size_t len;

        while (*p == '/') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        start = p;
        while (*p != '\0' && *p != '/') {
            p++;
        }
        len = (size_t)(p - start);
        if (len == 1 && start[0] == '.') {
            continue;
        }
        if (len == 2 && start[0] == '.' && start[1] == '.') {
            if (depth > 0) {
                depth--;
            } else if (!is_abs) {
                return -1;
            }
            continue;
        }
        if (depth >= 256) {
            return -1;
        }
        seg_starts[depth] = start;
        seg_lens[depth] = len;
        depth++;
    }

    if (is_abs) {
        tmp[pos++] = '/';
    }
    for (i = 0; i < depth; i++) {
        if (i > 0) {
            if (pos + 1 >= sizeof(tmp)) {
                return -1;
            }
            tmp[pos++] = '/';
        }
        if (pos + seg_lens[i] >= sizeof(tmp)) {
            return -1;
        }
        memcpy(tmp + pos, seg_starts[i], seg_lens[i]);
        pos += seg_lens[i];
    }
    if (pos == 0) {
        tmp[pos++] = is_abs ? '/' : '.';
    }
    tmp[pos] = '\0';

    if (pos + 1 > out_sz) {
        return -1;
    }
    memcpy(out_buf, tmp, pos + 1);
    return 0;
}

static utility_error_t cfg_parse_stream(
    utility_tri_cfg_t *cfg,
    FILE *fp,
    utility_cfg_extra_kv_fn extra_cb,
    void *extra_ctx
) {
    char line[2048];

    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char *trimmed;
        char *eq;
        char *key;
        char *val;
        int recognized = 0;
        utility_error_t rc;

        trimmed = cfg_trim_inplace(line);
        if (trimmed[0] == '\0' || trimmed[0] == '#' || trimmed[0] == ';') {
            continue;
        }

        eq = strchr(trimmed, '=');
        if (!eq) {
            /* Ignore non-key=value directives (e.g. APT-style 'deb ...' lines)
               unless caller wants to inspect them via extra_cb. */
            if (extra_cb) {
                if (extra_cb(trimmed, "", extra_ctx) != 0) {
                    return UTILITY_ERROR_INVALID_INPUT;
                }
            }
            continue;
        }

        *eq = '\0';
        key = cfg_trim_inplace(trimmed);
        val = cfg_unquote_inplace(cfg_trim_inplace(eq + 1));
        if (key[0] == '\0') {
            continue;
        }

        rc = utility_tri_cfg_set_kv(cfg, key, val, &recognized);
        if (rc != UTILITY_SUCCESS) {
            return rc;
        }
        if (!recognized && extra_cb) {
            if (extra_cb(key, val, extra_ctx) != 0) {
                return UTILITY_ERROR_INVALID_INPUT;
            }
        }
    }

    if (ferror(fp)) {
        return UTILITY_ERROR;
    }
    return UTILITY_SUCCESS;
}

void utility_tri_cfg_init(utility_tri_cfg_t *cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg_copy_str(cfg->debian_dir, sizeof(cfg->debian_dir), UTILITY_DEFAULT_DEBIAN_DIR);
    cfg_copy_str(cfg->fedora_dir, sizeof(cfg->fedora_dir), UTILITY_DEFAULT_FEDORA_DIR);
    cfg_copy_str(cfg->arch_dir, sizeof(cfg->arch_dir), UTILITY_DEFAULT_ARCH_DIR);
    cfg_copy_str(cfg->target_root, sizeof(cfg->target_root), UTILITY_DEFAULT_TARGET_ROOT);
    cfg_copy_str(cfg->mirror_url, sizeof(cfg->mirror_url), UTILITY_DEFAULT_MIRROR_URL);
    cfg_copy_str(cfg->suite, sizeof(cfg->suite), UTILITY_DEFAULT_SUITE);
    cfg_copy_str(cfg->component, sizeof(cfg->component), UTILITY_DEFAULT_COMPONENT);
    cfg_copy_str(cfg->arch, sizeof(cfg->arch), UTILITY_DEFAULT_ARCH);
    cfg->max_threads = UTILITY_CFG_DEFAULT_THREADS;
    cfg->connect_timeout_ms = 15000;
    cfg->io_timeout_ms = 30000;
    cfg->allow_live_root = 0;
    cfg->loaded_base = 0;
    cfg->loaded_overlay = 0;
}

utility_error_t utility_tri_cfg_set_kv(
    utility_tri_cfg_t *cfg,
    const char *key,
    const char *val,
    int *out_recognized
) {
    int ival;

    if (out_recognized) {
        *out_recognized = 0;
    }
    if (!cfg || !key || !val) {
        return UTILITY_ERROR_NULL_POINTER;
    }

    if (strcmp(key, "debian_dir") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_check_safe_path_value(val) != 0) return UTILITY_ERROR_INVALID_INPUT;
        cfg_copy_str(cfg->debian_dir, sizeof(cfg->debian_dir), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "fedora_dir") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_check_safe_path_value(val) != 0) return UTILITY_ERROR_INVALID_INPUT;
        cfg_copy_str(cfg->fedora_dir, sizeof(cfg->fedora_dir), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "arch_dir") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_check_safe_path_value(val) != 0) return UTILITY_ERROR_INVALID_INPUT;
        cfg_copy_str(cfg->arch_dir, sizeof(cfg->arch_dir), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "target_root") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_check_safe_path_value(val) != 0) return UTILITY_ERROR_INVALID_INPUT;
        cfg_copy_str(cfg->target_root, sizeof(cfg->target_root), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "mirror_url") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (val[0] == '\0' || strlen(val) >= UTILITY_CFG_URL_MAX) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg_copy_str(cfg->mirror_url, sizeof(cfg->mirror_url), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "suite") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (val[0] == '\0' || strlen(val) >= UTILITY_CFG_STR_MAX) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg_copy_str(cfg->suite, sizeof(cfg->suite), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "component") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (val[0] == '\0' || strlen(val) >= UTILITY_CFG_STR_MAX) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg_copy_str(cfg->component, sizeof(cfg->component), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "arch") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (val[0] == '\0' || strlen(val) >= UTILITY_CFG_STR_MAX) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg_copy_str(cfg->arch, sizeof(cfg->arch), val);
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "max_threads") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_parse_int(val, UTILITY_CFG_MIN_THREADS, UTILITY_CFG_MAX_THREADS, &ival) != 0) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg->max_threads = ival;
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "connect_timeout_ms") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_parse_int(val, 100, 300000, &ival) != 0) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg->connect_timeout_ms = ival;
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "io_timeout_ms") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_parse_int(val, 100, 600000, &ival) != 0) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg->io_timeout_ms = ival;
        return UTILITY_SUCCESS;
    }
    if (strcmp(key, "allow_live_root") == 0) {
        if (out_recognized) *out_recognized = 1;
        if (cfg_parse_bool(val, &ival) != 0) {
            return UTILITY_ERROR_INVALID_INPUT;
        }
        cfg->allow_live_root = ival;
        return UTILITY_SUCCESS;
    }

    return UTILITY_SUCCESS;
}

utility_error_t utility_tri_cfg_load_file(
    utility_tri_cfg_t *cfg,
    const char *path
) {
    FILE *fp;
    utility_error_t rc;

    if (!cfg || !path) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    utility_tri_cfg_init(cfg);

    fp = fopen(path, "r");
    if (!fp) {
        return UTILITY_ERROR;
    }
    rc = cfg_parse_stream(cfg, fp, NULL, NULL);
    fclose(fp);
    if (rc == UTILITY_SUCCESS) {
        cfg->loaded_base = 1;
    }
    return rc;
}

utility_error_t utility_tri_cfg_load_default(utility_tri_cfg_t *cfg) {
    FILE *fp;
    utility_error_t rc;

    if (!cfg) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    utility_tri_cfg_init(cfg);

    fp = fopen(UTILITY_DEFAULT_CONFIG_PATH, "r");
    if (!fp) {
        if (errno == ENOENT) {
            return UTILITY_SUCCESS;
        }
        return UTILITY_ERROR;
    }
    rc = cfg_parse_stream(cfg, fp, NULL, NULL);
    fclose(fp);
    if (rc == UTILITY_SUCCESS) {
        cfg->loaded_base = 1;
    }
    return rc;
}

utility_error_t utility_tri_cfg_overlay_file(
    utility_tri_cfg_t *cfg,
    const char *path,
    utility_cfg_extra_kv_fn extra_cb,
    void *extra_ctx
) {
    FILE *fp;
    utility_error_t rc;

    if (!cfg || !path) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    fp = fopen(path, "r");
    if (!fp) {
        return UTILITY_ERROR;
    }
    rc = cfg_parse_stream(cfg, fp, extra_cb, extra_ctx);
    fclose(fp);
    if (rc == UTILITY_SUCCESS) {
        cfg->loaded_overlay = 1;
    }
    return rc;
}

utility_error_t utility_tri_cfg_load_stack(
    utility_tri_cfg_t *cfg,
    const char *base_path,
    const char *overlay_path,
    utility_cfg_extra_kv_fn extra_cb,
    void *extra_ctx
) {
    utility_error_t rc;

    if (!cfg) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    if (base_path) {
        rc = utility_tri_cfg_load_file(cfg, base_path);
    } else {
        rc = utility_tri_cfg_load_default(cfg);
    }
    if (rc != UTILITY_SUCCESS) {
        return rc;
    }
    if (overlay_path) {
        rc = utility_tri_cfg_overlay_file(cfg, overlay_path, extra_cb, extra_ctx);
        if (rc != UTILITY_SUCCESS) {
            return rc;
        }
    }
    return UTILITY_SUCCESS;
}

utility_error_t utility_tri_cfg_resolve_paths(
    const utility_tri_cfg_t *cfg,
    utility_distro_id_t distro,
    utility_repo_paths_t *out_paths
) {
    const char *base = NULL;

    if (!cfg || !out_paths) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    memset(out_paths, 0, sizeof(*out_paths));

    switch (distro) {
        case UTILITY_DISTRO_DEBIAN:
            base = cfg->debian_dir;
            break;
        case UTILITY_DISTRO_FEDORA:
            base = cfg->fedora_dir;
            break;
        case UTILITY_DISTRO_ARCH:
            base = cfg->arch_dir;
            break;
        default:
            return UTILITY_ERROR_INVALID_INPUT;
    }

    if (!base || base[0] == '\0') {
        return UTILITY_ERROR_INVALID_INPUT;
    }

    cfg_copy_str(out_paths->base_dir, sizeof(out_paths->base_dir), base);
    if (cfg_join_path(out_paths->pkginfo_bin, sizeof(out_paths->pkginfo_bin), base, "pkginfo.bin") != 0 ||
        cfg_join_path(out_paths->autocomplete_bin, sizeof(out_paths->autocomplete_bin), base, "autocomplete.bin") != 0 ||
        cfg_join_path(out_paths->installed_dir, sizeof(out_paths->installed_dir), base, "installed") != 0 ||
        cfg_join_path(out_paths->cache_dir, sizeof(out_paths->cache_dir), base, "cache") != 0) {
        return UTILITY_ERROR_BUFFER_OVERFLOW;
    }

    return UTILITY_SUCCESS;
}

utility_error_t utility_tri_cfg_check_live_root(
    const utility_tri_cfg_t *cfg,
    int *out_is_live_root
) {
    char lexical[UTILITY_CFG_PATH_MAX];
    struct stat st_root;
    struct stat st_target;
    const char *env_val;
    int is_root = 0;

    if (out_is_live_root) {
        *out_is_live_root = 0;
    }
    if (!cfg) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    if (cfg->target_root[0] == '\0') {
        return UTILITY_ERROR_INVALID_INPUT;
    }

    if (cfg_normalize_path_lexical(cfg->target_root, lexical, sizeof(lexical)) != 0) {
        return UTILITY_ERROR_INVALID_INPUT;
    }
    if (strcmp(lexical, "/") == 0) {
        is_root = 1;
    } else if (stat("/", &st_root) == 0 && stat(cfg->target_root, &st_target) == 0) {
        if (st_target.st_dev == st_root.st_dev && st_target.st_ino == st_root.st_ino) {
            is_root = 1;
        }
    }

    if (out_is_live_root) {
        *out_is_live_root = is_root;
    }

    if (is_root) {
        env_val = getenv(UTILITY_LIVE_ROOT_ENV_VAR);
        if (!cfg->allow_live_root || !env_val || strcmp(env_val, "1") != 0) {
            return UTILITY_ERR_LIVE_ROOT_BLOCKED;
        }
    }

    return UTILITY_SUCCESS;
}
