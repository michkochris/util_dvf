/******************************************************************************
- Filename:    utility_tri_pkg.h
- Author:      <michkochris@gmail.com>
- Date:        2026-12-19
- Description: Layer 0 pure C89 Tri-Distro Package Engine Public ABI
               (uniform tri_repo_ops_t contract, hybrid pkginfo.bin &
                autocomplete.bin binary DB, and 4-gate pre-write unpack).
- LICENSE:     GPLv3
 ******************************************************************************/

#ifndef UTILITY_TRI_PKG_H
#define UTILITY_TRI_PKG_H

#include "utility_portable.h"
#include "utility_defensive.h"
#include "utility_config.h"
#include "utility_net.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UTILITY_PKG_FORMAT_UNKNOWN = 0,
    UTILITY_PKG_FORMAT_DEB     = 1,
    UTILITY_PKG_FORMAT_ALPM    = 2,
    UTILITY_PKG_FORMAT_RPM     = 3
} utility_pkg_format_t;

/* --- Hybrid Binary Store Records (pkginfo.bin & autocomplete.bin) --- */

#define UTILITY_PKG_NAME_MAX     128
#define UTILITY_PKG_VER_MAX       64
#define UTILITY_PKG_ARCH_MAX      32
#define UTILITY_PKG_FILE_MAX     256

typedef struct {
    char     name[UTILITY_PKG_NAME_MAX];
    char     version[UTILITY_PKG_VER_MAX];
    char     arch[UTILITY_PKG_ARCH_MAX];
    char     filename[UTILITY_PKG_FILE_MAX];
    char     sha256[65];
    uint64_t size;
} utility_pkg_record_t;

/* Uniform Distro-Separated Repository & Primitive Install Contract */
typedef struct {
    utility_distro_id_t distro;
    const char         *name;

    /* Fetch distro repo metadata over utility_net and write pkginfo.bin + autocomplete.bin */
    utility_error_t (*sync_index)(
        const utility_tri_cfg_t *cfg,
        utility_progress_fn progress_cb,
        void *progress_ctx,
        uint32_t *out_pkg_count
    );

    /* Stream-index a local Packages metadata file into pkginfo.bin + autocomplete.bin */
    utility_error_t (*index_from_file)(
        const utility_tri_cfg_t *cfg,
        const char *packages_path,
        uint32_t *out_pkg_count
    );

    /* Resolve package names via pkginfo.bin into distro-blind download jobs */
    utility_error_t (*build_download_jobs)(
        const utility_tri_cfg_t *cfg,
        const char *const *pkg_names,
        size_t pkg_count,
        utility_dl_job_t *out_jobs,
        char (*url_bufs)[UTILITY_CFG_URL_MAX],
        char (*dest_bufs)[UTILITY_CFG_PATH_MAX],
        char (*sha_bufs)[65],
        size_t *out_job_count
    );

    /* 4-Gate Zero-Disk-Touch Primitive Install (Live-Root Latch -> Arch -> SHA256 -> Pre-Write ELF Audit -> Extract) */
    utility_error_t (*install_primitive)(
        const utility_tri_cfg_t *cfg,
        const char *pkg_path,
        const char *expected_sha256,
        const char *expected_arch
    );
} utility_tri_repo_ops_t;

/* Retrieve uniform distro backend ops (DEBIAN active, FEDORA/ARCH cleanly stubbed) */
const utility_tri_repo_ops_t *utility_tri_pkg_get_ops(utility_distro_id_t distro);

/* Convenience dispatchers */
utility_error_t utility_tri_pkg_sync_index(
    const utility_tri_cfg_t *cfg,
    utility_distro_id_t distro,
    utility_progress_fn progress_cb,
    void *progress_ctx,
    uint32_t *out_pkg_count
);

utility_error_t utility_tri_pkg_install_primitive(
    const utility_tri_cfg_t *cfg,
    utility_distro_id_t distro,
    const char *pkg_path,
    const char *expected_sha256,
    const char *expected_arch
);

/* Binary DB query helpers (O(log N) binary search over pkginfo.bin & autocomplete.bin) */
utility_error_t utility_pkginfo_lookup(
    const char *pkginfo_bin_path,
    const char *pkg_name,
    utility_pkg_record_t *out_record
);

utility_error_t utility_autocomplete_prefix(
    const char *autocomplete_bin_path,
    const char *prefix,
    char (*out_names)[UTILITY_PKG_NAME_MAX],
    size_t max_matches,
    size_t *out_match_count
);

/* Pre-write ELF e_machine verification helper (pure C89, zero globals) */
utility_error_t utility_tri_pkg_check_elf_arch(
    const unsigned char *header_buf,
    size_t buf_len,
    const char *expected_deb_arch
);

/* --- Existing Public API preserved for full backward compatibility --- */
utility_pkg_format_t utility_tri_pkg_probe(const char *filepath);
utility_error_t utility_tri_pkg_inspect(const char *filepath);
utility_error_t utility_tri_pkg_extract(const char *filepath, const char *dest_dir);
utility_error_t utility_tri_pkg_pack(const char *source_dir, const char *dest_file, utility_pkg_format_t format);
int utility_tri_pkg_vercmp(const char *v1, const char *v2, utility_pkg_format_t format);

#ifdef __cplusplus
}
#endif

#endif /* UTILITY_TRI_PKG_H */
