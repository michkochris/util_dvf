/******************************************************************************
- Filename:    utility_tri_pkg_alpm.c
- Author:      <michkochris@gmail.com>
- Date:        2026-12-19
- Description: Layer 0 Priority 3 Arch Linux ALPM Package Backend (Clean Stub
               conforming to uniform utility_tri_repo_ops_t contract).
- LICENSE:     GPLv3
 ******************************************************************************/

#include "utility_tri_pkg_internal.h"

static utility_error_t alpm_sync_index(
    const utility_tri_cfg_t *cfg,
    utility_progress_fn progress_cb,
    void *progress_ctx,
    uint32_t *out_pkg_count
) {
    (void)cfg;
    (void)progress_cb;
    (void)progress_ctx;
    if (out_pkg_count) *out_pkg_count = 0;
    return UTILITY_ERR_NOT_IMPLEMENTED;
}

static utility_error_t alpm_index_from_file(
    const utility_tri_cfg_t *cfg,
    const char *packages_path,
    uint32_t *out_pkg_count
) {
    (void)cfg;
    (void)packages_path;
    if (out_pkg_count) *out_pkg_count = 0;
    return UTILITY_ERR_NOT_IMPLEMENTED;
}

static utility_error_t alpm_build_download_jobs(
    const utility_tri_cfg_t *cfg,
    const char *const *pkg_names,
    size_t pkg_count,
    utility_dl_job_t *out_jobs,
    char (*url_bufs)[UTILITY_CFG_URL_MAX],
    char (*dest_bufs)[UTILITY_CFG_PATH_MAX],
    char (*sha_bufs)[65],
    size_t *out_job_count
) {
    (void)cfg;
    (void)pkg_names;
    (void)pkg_count;
    (void)out_jobs;
    (void)url_bufs;
    (void)dest_bufs;
    (void)sha_bufs;
    if (out_job_count) *out_job_count = 0;
    return UTILITY_ERR_NOT_IMPLEMENTED;
}

static utility_error_t alpm_install_primitive(
    const utility_tri_cfg_t *cfg,
    const char *pkg_path,
    const char *expected_sha256,
    const char *expected_arch
) {
    (void)cfg;
    (void)pkg_path;
    (void)expected_sha256;
    (void)expected_arch;
    return UTILITY_ERR_NOT_IMPLEMENTED;
}

const utility_tri_repo_ops_t g_utility_tri_alpm_ops = {
    UTILITY_DISTRO_ARCH,
    "arch-alpm",
    alpm_sync_index,
    alpm_index_from_file,
    alpm_build_download_jobs,
    alpm_install_primitive
};

utility_error_t utility_tri_pkg_alpm_inspect(const char *filepath) {
    (void)filepath;
    return UTILITY_ERR_NOT_IMPLEMENTED;
}

utility_error_t utility_tri_pkg_alpm_extract(const char *filepath, const char *dest_dir) {
    (void)filepath;
    (void)dest_dir;
    return UTILITY_ERR_NOT_IMPLEMENTED;
}

int utility_tri_pkg_alpm_vercmp(const char *v1, const char *v2) {
    return utility_tri_pkg_deb_vercmp(v1, v2);
}
