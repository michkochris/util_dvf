/******************************************************************************
- Filename:    utility_config.h
- Author:      <michkochris@gmail.com>
- Date:        2026-12-19
- Description: Layer 0 pure C89 key=value configuration loader, upper-layer
               inheritance overlay, repo path resolver, and "/" live-root latch.
- LICENSE:     GPLv3
 ******************************************************************************/

#ifndef ARCH_UTILS_UTILITY_CONFIG_H
#define ARCH_UTILS_UTILITY_CONFIG_H

#include "utility_portable.h"
#include "utility_defensive.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UTILITY_CFG_PATH_MAX        1024
#define UTILITY_CFG_URL_MAX         1024
#define UTILITY_CFG_STR_MAX          128

#define UTILITY_DEFAULT_CONFIG_PATH "/etc/arch-utils/arch-utils-config"
#define UTILITY_DEFAULT_DEBIAN_DIR  "/srv/lib/runepkg_dir/runepkg_db"
#define UTILITY_DEFAULT_FEDORA_DIR  "/srv/lib/util_dvf_dir/util_dvf_db"
#define UTILITY_DEFAULT_ARCH_DIR    "/srv/lib/pacfiend_dir/pacfiend_db"
#define UTILITY_DEFAULT_TARGET_ROOT "/tmp/arch-utils-sysroot"
#define UTILITY_DEFAULT_MIRROR_URL  "http://deb.debian.org/debian"
#define UTILITY_DEFAULT_SUITE       "stable"
#define UTILITY_DEFAULT_COMPONENT   "main"
#define UTILITY_DEFAULT_ARCH        "amd64"

#define UTILITY_CFG_MIN_THREADS        1
#define UTILITY_CFG_MAX_THREADS       32
#define UTILITY_CFG_DEFAULT_THREADS    4

#define UTILITY_LIVE_ROOT_ENV_VAR   "ARCH_UTILS_ALLOW_LIVE_ROOT"

typedef enum {
    UTILITY_DISTRO_DEBIAN = 0,
    UTILITY_DISTRO_FEDORA = 1,
    UTILITY_DISTRO_ARCH   = 2
} utility_distro_id_t;

/*
 * Explicit Layer 0 configuration context (zero mutable global state).
 * Passed by pointer to utility_net and utility_tri_pkg primitives.
 */
typedef struct {
    char debian_dir[UTILITY_CFG_PATH_MAX];
    char fedora_dir[UTILITY_CFG_PATH_MAX];
    char arch_dir[UTILITY_CFG_PATH_MAX];
    char target_root[UTILITY_CFG_PATH_MAX];
    char mirror_url[UTILITY_CFG_URL_MAX];
    char suite[UTILITY_CFG_STR_MAX];
    char component[UTILITY_CFG_STR_MAX];
    char arch[UTILITY_CFG_STR_MAX];
    int  max_threads;
    int  connect_timeout_ms;
    int  io_timeout_ms;
    int  allow_live_root;
    int  loaded_base;
    int  loaded_overlay;
} utility_tri_cfg_t;

/*
 * Resolved hybrid binary DB layout for a given distro directory:
 *   <base_dir>/pkginfo.bin
 *   <base_dir>/autocomplete.bin
 *   <base_dir>/installed
 *   <base_dir>/cache
 */
typedef struct {
    char base_dir[UTILITY_CFG_PATH_MAX];
    char pkginfo_bin[UTILITY_CFG_PATH_MAX];
    char autocomplete_bin[UTILITY_CFG_PATH_MAX];
    char installed_dir[UTILITY_CFG_PATH_MAX];
    char cache_dir[UTILITY_CFG_PATH_MAX];
} utility_repo_paths_t;

/*
 * Optional callback invoked by utility_tri_cfg_overlay_file() for keys not
 * owned by Layer 0 (e.g. runepkgconfig or future omnivaultconfig keys).
 * Return 0 to continue parsing, non-zero to abort with UTILITY_ERROR_INVALID_INPUT.
 */
typedef int (*utility_cfg_extra_kv_fn)(const char *key, const char *val, void *ctx);

/* Populate cfg with safe non-root defaults. */
void utility_tri_cfg_init(utility_tri_cfg_t *cfg);

/*
 * Apply a single key=value pair to cfg.
 * If key is recognized by Layer 0, sets *out_recognized = 1 (when non-NULL).
 * Unknown keys leave *out_recognized = 0 and return UTILITY_SUCCESS so overlays
 * can forward them cleanly without error.
 */
utility_error_t utility_tri_cfg_set_kv(
    utility_tri_cfg_t *cfg,
    const char *key,
    const char *val,
    int *out_recognized
);

/*
 * Reset cfg to defaults and load a base key=value config file.
 * Fails if path is NULL or cannot be opened.
 */
utility_error_t utility_tri_cfg_load_file(
    utility_tri_cfg_t *cfg,
    const char *path
);

/*
 * Initialize cfg with defaults and load /etc/arch-utils/arch-utils-config if
 * present. Missing default file is not an error (safe defaults remain active).
 */
utility_error_t utility_tri_cfg_load_default(utility_tri_cfg_t *cfg);

/*
 * Overlay an upper-layer key=value file (e.g. omnivaultconfig / runepkgconfig)
 * onto an already-initialized utility_tri_cfg_t. Recognized Layer 0 keys
 * override base values; non-Layer-0 keys are passed to extra_cb if non-NULL.
 */
utility_error_t utility_tri_cfg_overlay_file(
    utility_tri_cfg_t *cfg,
    const char *path,
    utility_cfg_extra_kv_fn extra_cb,
    void *extra_ctx
);

/*
 * Full inheritance helper:
 *   1. utility_tri_cfg_init(cfg)
 *   2. Load base_path (or default /etc/arch-utils/arch-utils-config if NULL;
 *      missing default file is tolerated)
 *   3. If overlay_path != NULL, overlay it on top via extra_cb
 */
utility_error_t utility_tri_cfg_load_stack(
    utility_tri_cfg_t *cfg,
    const char *base_path,
    const char *overlay_path,
    utility_cfg_extra_kv_fn extra_cb,
    void *extra_ctx
);

/*
 * Resolve hybrid binary DB paths for the selected distro.
 */
utility_error_t utility_tri_cfg_resolve_paths(
    const utility_tri_cfg_t *cfg,
    utility_distro_id_t distro,
    utility_repo_paths_t *out_paths
);

/*
 * Gate 1 Hard Live-Root Latch:
 * Canonicalizes cfg->target_root and verifies whether it resolves to "/".
 * If it resolves to "/", sets *out_is_live_root = 1 (when non-NULL) and
 * requires BOTH cfg->allow_live_root == 1 AND
 * getenv("ARCH_UTILS_ALLOW_LIVE_ROOT") == "1", otherwise returns
 * UTILITY_ERR_LIVE_ROOT_BLOCKED.
 */
utility_error_t utility_tri_cfg_check_live_root(
    const utility_tri_cfg_t *cfg,
    int *out_is_live_root
);

#ifdef __cplusplus
}
#endif

#endif /* ARCH_UTILS_UTILITY_CONFIG_H */
