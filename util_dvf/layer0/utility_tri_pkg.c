/******************************************************************************
- Filename:    utility_tri_pkg.c
- Author:      <michkochris@gmail.com>
- Date:        2026-12-19
- Description: Layer 0 pure C89 Tri-Distro Package Engine Dispatcher,
               Hybrid Binary Store (pkginfo.bin + autocomplete.bin) I/O,
               and ELF e_machine Cross-Arch Guard.
- LICENSE:     GPLv3
 ******************************************************************************/

#include "utility_tri_pkg.h"
#include "utility_tri_pkg_internal.h"
#include <ctype.h>

/* ELF e_machine constants */
#define TRI_EM_386      3U
#define TRI_EM_ARM      40U
#define TRI_EM_X86_64   62U
#define TRI_EM_AARCH64  183U
#define TRI_EM_RISCV    243U

/* Binary store magic markers */
static const unsigned char g_pkginfo_magic[4] = { 'A', 'U', 'P', 'I' };
static const unsigned char g_ac_magic[4]      = { 'A', 'U', 'A', 'C' };

typedef struct {
    unsigned char magic[4];
    uint32_t      version;
    uint32_t      record_count;
    uint32_t      record_size;
} pkginfo_file_hdr_t;

typedef struct {
    unsigned char magic[4];
    uint32_t      version;
    uint32_t      name_count;
    uint32_t      string_bytes;
} ac_file_hdr_t;

const char *utility_tri_pkg_norm_arch(const char *arch) {
    if (!arch || arch[0] == '\0') {
        return "amd64";
    }
    if (strcmp(arch, "x86_64") == 0 || strcmp(arch, "amd64") == 0) {
        return "amd64";
    }
    if (strcmp(arch, "aarch64") == 0 || strcmp(arch, "arm64") == 0) {
        return "arm64";
    }
    if (strcmp(arch, "i386") == 0 || strcmp(arch, "i686") == 0 || strcmp(arch, "x86") == 0) {
        return "i386";
    }
    if (strcmp(arch, "armv7l") == 0 || strcmp(arch, "armhf") == 0) {
        return "armhf";
    }
    if (strcmp(arch, "riscv64") == 0) {
        return "riscv64";
    }
    return arch;
}

utility_error_t utility_tri_pkg_check_elf_arch(
    const unsigned char *header_buf,
    size_t buf_len,
    const char *expected_deb_arch
) {
    unsigned char ei_class;
    unsigned char ei_data;
    unsigned int e_machine;
    const char *norm;

    if (!header_buf || buf_len < 20) {
        return UTILITY_SUCCESS;
    }
    if (header_buf[0] != 0x7FU || header_buf[1] != 'E' ||
        header_buf[2] != 'L'  || header_buf[3] != 'F') {
        /* Not an ELF binary (text, script, config, data) */
        return UTILITY_SUCCESS;
    }

    ei_class = header_buf[4];
    ei_data  = header_buf[5];
    if (ei_class != 1U && ei_class != 2U) {
        return UTILITY_ERR_ARCH_MISMATCH;
    }

    if (ei_data == 2U) {
        e_machine = ((unsigned int)header_buf[18] << 8) | (unsigned int)header_buf[19];
    } else if (ei_data == 1U) {
        e_machine = (unsigned int)header_buf[18] | ((unsigned int)header_buf[19] << 8);
    } else {
        return UTILITY_ERR_ARCH_MISMATCH;
    }

    norm = utility_tri_pkg_norm_arch(expected_deb_arch);
    if (strcmp(norm, "amd64") == 0) {
        return (e_machine == TRI_EM_X86_64) ? UTILITY_SUCCESS : UTILITY_ERR_ARCH_MISMATCH;
    }
    if (strcmp(norm, "arm64") == 0) {
        return (e_machine == TRI_EM_AARCH64) ? UTILITY_SUCCESS : UTILITY_ERR_ARCH_MISMATCH;
    }
    if (strcmp(norm, "i386") == 0) {
        return (e_machine == TRI_EM_386) ? UTILITY_SUCCESS : UTILITY_ERR_ARCH_MISMATCH;
    }
    if (strcmp(norm, "armhf") == 0 || strcmp(norm, "armel") == 0) {
        return (e_machine == TRI_EM_ARM) ? UTILITY_SUCCESS : UTILITY_ERR_ARCH_MISMATCH;
    }
    if (strcmp(norm, "riscv64") == 0) {
        return (e_machine == TRI_EM_RISCV) ? UTILITY_SUCCESS : UTILITY_ERR_ARCH_MISMATCH;
    }
    if (strcmp(norm, "all") == 0) {
        /* Architecture: all packages must NOT contain native ELF binaries */
        return UTILITY_ERR_ARCH_MISMATCH;
    }
    return UTILITY_ERR_ARCH_MISMATCH;
}

utility_error_t utility_tri_pkg_mkdir_p(const char *dir_path, mode_t mode) {
    char tmp[UTILITY_CFG_PATH_MAX];
    size_t len;
    size_t i;

    if (!dir_path || dir_path[0] == '\0') {
        return UTILITY_ERROR_NULL_POINTER;
    }
    len = strlen(dir_path);
    if (len >= sizeof(tmp)) {
        return UTILITY_ERROR_BUFFER_OVERFLOW;
    }
    memcpy(tmp, dir_path, len + 1);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }

    for (i = 1; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (mkdir(tmp, mode) != 0 && errno != EEXIST) {
                return UTILITY_ERROR;
            }
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) {
        return UTILITY_ERROR;
    }
    return UTILITY_SUCCESS;
}

static int pkg_record_cmp(const void *a, const void *b) {
    const utility_pkg_record_t *ra = (const utility_pkg_record_t *)a;
    const utility_pkg_record_t *rb = (const utility_pkg_record_t *)b;
    return strcmp(ra->name, rb->name);
}

utility_error_t utility_tri_pkg_write_binary_stores(
    const utility_repo_paths_t *paths,
    utility_pkg_record_t *records,
    size_t count
) {
    char pi_tmp[UTILITY_CFG_PATH_MAX + 8];
    char ac_tmp[UTILITY_CFG_PATH_MAX + 8];
    FILE *fp;
    pkginfo_file_hdr_t phdr;
    ac_file_hdr_t ahdr;
    uint32_t *offsets = NULL;
    uint32_t str_bytes = 0;
    size_t i;
    utility_error_t rc;

    if (!paths) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    if (count > 0 && !records) {
        return UTILITY_ERROR_NULL_POINTER;
    }

    rc = utility_tri_pkg_mkdir_p(paths->base_dir, 0755);
    if (rc != UTILITY_SUCCESS) {
        return rc;
    }
    (void)utility_tri_pkg_mkdir_p(paths->installed_dir, 0755);
    (void)utility_tri_pkg_mkdir_p(paths->cache_dir, 0755);

    if (count > 1) {
        qsort(records, count, sizeof(utility_pkg_record_t), pkg_record_cmp);
    }

    /* 1. Write pkginfo.bin atomically */
    if (strlen(paths->pkginfo_bin) + 5 >= sizeof(pi_tmp) ||
        strlen(paths->autocomplete_bin) + 5 >= sizeof(ac_tmp)) {
        return UTILITY_ERROR_BUFFER_OVERFLOW;
    }
    sprintf(pi_tmp, "%s.tmp", paths->pkginfo_bin);
    sprintf(ac_tmp, "%s.tmp", paths->autocomplete_bin);

    fp = fopen(pi_tmp, "wb");
    if (!fp) {
        return UTILITY_ERROR;
    }
    memcpy(phdr.magic, g_pkginfo_magic, 4);
    phdr.version = 1U;
    phdr.record_count = (uint32_t)count;
    phdr.record_size = (uint32_t)sizeof(utility_pkg_record_t);

    if (fwrite(&phdr, sizeof(phdr), 1, fp) != 1) {
        fclose(fp);
        unlink(pi_tmp);
        return UTILITY_ERROR;
    }
    if (count > 0 && fwrite(records, sizeof(utility_pkg_record_t), count, fp) != count) {
        fclose(fp);
        unlink(pi_tmp);
        return UTILITY_ERROR;
    }
    if (fclose(fp) != 0) {
        unlink(pi_tmp);
        return UTILITY_ERROR;
    }
    if (rename(pi_tmp, paths->pkginfo_bin) != 0) {
        unlink(pi_tmp);
        return UTILITY_ERROR;
    }

    /* 2. Write autocomplete.bin atomically */
    if (count > 0) {
        offsets = (uint32_t *)malloc(count * sizeof(uint32_t));
        if (!offsets) {
            return UTILITY_ERROR_MEMORY_ALLOCATION;
        }
        for (i = 0; i < count; i++) {
            offsets[i] = str_bytes;
            str_bytes += (uint32_t)(strlen(records[i].name) + 1);
        }
    }

    fp = fopen(ac_tmp, "wb");
    if (!fp) {
        free(offsets);
        return UTILITY_ERROR;
    }
    memcpy(ahdr.magic, g_ac_magic, 4);
    ahdr.version = 1U;
    ahdr.name_count = (uint32_t)count;
    ahdr.string_bytes = str_bytes;

    if (fwrite(&ahdr, sizeof(ahdr), 1, fp) != 1) {
        fclose(fp);
        free(offsets);
        unlink(ac_tmp);
        return UTILITY_ERROR;
    }
    if (count > 0 && fwrite(offsets, sizeof(uint32_t), count, fp) != count) {
        fclose(fp);
        free(offsets);
        unlink(ac_tmp);
        return UTILITY_ERROR;
    }
    for (i = 0; i < count; i++) {
        size_t nlen = strlen(records[i].name) + 1;
        if (fwrite(records[i].name, 1, nlen, fp) != nlen) {
            fclose(fp);
            free(offsets);
            unlink(ac_tmp);
            return UTILITY_ERROR;
        }
    }
    free(offsets);
    if (fclose(fp) != 0) {
        unlink(ac_tmp);
        return UTILITY_ERROR;
    }
    if (rename(ac_tmp, paths->autocomplete_bin) != 0) {
        unlink(ac_tmp);
        return UTILITY_ERROR;
    }
    return UTILITY_SUCCESS;
}

utility_error_t utility_pkginfo_lookup(
    const char *pkginfo_bin_path,
    const char *pkg_name,
    utility_pkg_record_t *out_record
) {
    FILE *fp;
    pkginfo_file_hdr_t hdr;
    uint32_t lo;
    uint32_t hi;

    if (!pkginfo_bin_path || !pkg_name || !out_record) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    fp = fopen(pkginfo_bin_path, "rb");
    if (!fp) {
        return UTILITY_ERROR;
    }
    if (fread(&hdr, sizeof(hdr), 1, fp) != 1 ||
        memcmp(hdr.magic, g_pkginfo_magic, 4) != 0 ||
        hdr.version != 1U ||
        hdr.record_size != (uint32_t)sizeof(utility_pkg_record_t)) {
        fclose(fp);
        return UTILITY_ERR_PROTOCOL;
    }
    if (hdr.record_count == 0) {
        fclose(fp);
        return UTILITY_ERROR;
    }

    lo = 0;
    hi = hdr.record_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2U;
        utility_pkg_record_t rec;
        int cmp;
        long off = (long)(sizeof(hdr) + (size_t)mid * sizeof(utility_pkg_record_t));

        if (fseek(fp, off, SEEK_SET) != 0 || fread(&rec, sizeof(rec), 1, fp) != 1) {
            fclose(fp);
            return UTILITY_ERROR;
        }
        cmp = strcmp(rec.name, pkg_name);
        if (cmp == 0) {
            *out_record = rec;
            fclose(fp);
            return UTILITY_SUCCESS;
        }
        if (cmp < 0) {
            lo = mid + 1U;
        } else {
            hi = mid;
        }
    }

    fclose(fp);
    return UTILITY_ERROR;
}

utility_error_t utility_autocomplete_prefix(
    const char *autocomplete_bin_path,
    const char *prefix,
    char (*out_names)[UTILITY_PKG_NAME_MAX],
    size_t max_matches,
    size_t *out_match_count
) {
    FILE *fp;
    ac_file_hdr_t hdr;
    uint32_t *offsets = NULL;
    char *strtab = NULL;
    size_t plen;
    uint32_t lo;
    uint32_t hi;
    size_t found = 0;

    if (out_match_count) {
        *out_match_count = 0;
    }
    if (!autocomplete_bin_path || !prefix || !out_names || max_matches == 0) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    fp = fopen(autocomplete_bin_path, "rb");
    if (!fp) {
        return UTILITY_ERROR;
    }
    if (fread(&hdr, sizeof(hdr), 1, fp) != 1 ||
        memcmp(hdr.magic, g_ac_magic, 4) != 0 ||
        hdr.version != 1U) {
        fclose(fp);
        return UTILITY_ERR_PROTOCOL;
    }
    if (hdr.name_count == 0 || hdr.string_bytes == 0) {
        fclose(fp);
        return UTILITY_SUCCESS;
    }
    if (hdr.name_count > 1000000U || hdr.string_bytes > 64U * 1024U * 1024U) {
        fclose(fp);
        return UTILITY_ERROR_SIZE_LIMIT;
    }

    offsets = (uint32_t *)malloc((size_t)hdr.name_count * sizeof(uint32_t));
    strtab = (char *)malloc((size_t)hdr.string_bytes + 1);
    if (!offsets || !strtab) {
        free(offsets);
        free(strtab);
        fclose(fp);
        return UTILITY_ERROR_MEMORY_ALLOCATION;
    }
    if (fread(offsets, sizeof(uint32_t), (size_t)hdr.name_count, fp) != (size_t)hdr.name_count ||
        fread(strtab, 1, (size_t)hdr.string_bytes, fp) != (size_t)hdr.string_bytes) {
        free(offsets);
        free(strtab);
        fclose(fp);
        return UTILITY_ERR_TRUNCATED;
    }
    strtab[hdr.string_bytes] = '\0';
    fclose(fp);

    /* Lower-bound binary search for first name >= prefix */
    plen = strlen(prefix);
    lo = 0;
    hi = hdr.name_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2U;
        uint32_t off = offsets[mid];
        const char *name = (off < hdr.string_bytes) ? (strtab + off) : "";
        if (strcmp(name, prefix) < 0) {
            lo = mid + 1U;
        } else {
            hi = mid;
        }
    }

    while (lo < hdr.name_count && found < max_matches) {
        uint32_t off = offsets[lo];
        const char *name = (off < hdr.string_bytes) ? (strtab + off) : "";
        if (strncmp(name, prefix, plen) != 0) {
            break;
        }
        {
            size_t n = strlen(name);
            if (n >= UTILITY_PKG_NAME_MAX) n = UTILITY_PKG_NAME_MAX - 1;
            memcpy(out_names[found], name, n);
            out_names[found][n] = '\0';
            found++;
        }
        lo++;
    }

    free(offsets);
    free(strtab);
    if (out_match_count) {
        *out_match_count = found;
    }
    return UTILITY_SUCCESS;
}

const utility_tri_repo_ops_t *utility_tri_pkg_get_ops(utility_distro_id_t distro) {
    switch (distro) {
        case UTILITY_DISTRO_DEBIAN:
            return &g_utility_tri_deb_ops;
        case UTILITY_DISTRO_FEDORA:
            return &g_utility_tri_rpm_ops;
        case UTILITY_DISTRO_ARCH:
            return &g_utility_tri_alpm_ops;
        default:
            return NULL;
    }
}

utility_error_t utility_tri_pkg_sync_index(
    const utility_tri_cfg_t *cfg,
    utility_distro_id_t distro,
    utility_progress_fn progress_cb,
    void *progress_ctx,
    uint32_t *out_pkg_count
) {
    const utility_tri_repo_ops_t *ops = utility_tri_pkg_get_ops(distro);
    if (!ops || !ops->sync_index) {
        return UTILITY_ERR_NOT_IMPLEMENTED;
    }
    return ops->sync_index(cfg, progress_cb, progress_ctx, out_pkg_count);
}

utility_error_t utility_tri_pkg_install_primitive(
    const utility_tri_cfg_t *cfg,
    utility_distro_id_t distro,
    const char *pkg_path,
    const char *expected_sha256,
    const char *expected_arch
) {
    const utility_tri_repo_ops_t *ops = utility_tri_pkg_get_ops(distro);
    if (!ops || !ops->install_primitive) {
        return UTILITY_ERR_NOT_IMPLEMENTED;
    }
    return ops->install_primitive(cfg, pkg_path, expected_sha256, expected_arch);
}

/* --- Preserved Public API --- */

utility_pkg_format_t utility_tri_pkg_probe(const char *filepath) {
    if (!filepath) return UTILITY_PKG_FORMAT_UNKNOWN;

    if (strstr(filepath, ".deb")) return UTILITY_PKG_FORMAT_DEB;
    if (strstr(filepath, ".pkg.tar.zst") || strstr(filepath, ".pkg.tar.xz")) return UTILITY_PKG_FORMAT_ALPM;
    if (strstr(filepath, ".rpm")) return UTILITY_PKG_FORMAT_RPM;

    return UTILITY_PKG_FORMAT_UNKNOWN;
}

utility_error_t utility_tri_pkg_inspect(const char *filepath) {
    utility_pkg_format_t fmt = utility_tri_pkg_probe(filepath);
    switch (fmt) {
        case UTILITY_PKG_FORMAT_DEB:  return utility_tri_pkg_deb_inspect(filepath);
        case UTILITY_PKG_FORMAT_ALPM: return utility_tri_pkg_alpm_inspect(filepath);
        case UTILITY_PKG_FORMAT_RPM:  return utility_tri_pkg_rpm_inspect(filepath);
        default: return UTILITY_ERROR_INVALID_INPUT;
    }
}

utility_error_t utility_tri_pkg_extract(const char *filepath, const char *dest_dir) {
    utility_pkg_format_t fmt = utility_tri_pkg_probe(filepath);
    switch (fmt) {
        case UTILITY_PKG_FORMAT_DEB:  return utility_tri_pkg_deb_extract(filepath, dest_dir);
        case UTILITY_PKG_FORMAT_ALPM: return utility_tri_pkg_alpm_extract(filepath, dest_dir);
        case UTILITY_PKG_FORMAT_RPM:  return utility_tri_pkg_rpm_extract(filepath, dest_dir);
        default: return UTILITY_ERROR_INVALID_INPUT;
    }
}

utility_error_t utility_tri_pkg_pack(const char *source_dir, const char *dest_file, utility_pkg_format_t format) {
    (void)source_dir;
    (void)dest_file;
    (void)format;
    return UTILITY_ERR_NOT_IMPLEMENTED;
}

int utility_tri_pkg_vercmp(const char *v1, const char *v2, utility_pkg_format_t format) {
    switch (format) {
        case UTILITY_PKG_FORMAT_DEB:  return utility_tri_pkg_deb_vercmp(v1, v2);
        case UTILITY_PKG_FORMAT_ALPM: return utility_tri_pkg_alpm_vercmp(v1, v2);
        case UTILITY_PKG_FORMAT_RPM:  return utility_tri_pkg_rpm_vercmp(v1, v2);
        default: return utility_tri_pkg_deb_vercmp(v1, v2);
    }
}

utility_error_t utility_tri_pkg_sink(const char *dest_dir, const char *file_path, const void *data, size_t size) {
    char full_path[UTILITY_CFG_PATH_MAX];
    size_t dlen;
    size_t flen;
    FILE *f;

    if (!dest_dir || !file_path) {
        return UTILITY_ERROR_NULL_POINTER;
    }
    if (strstr(file_path, "..") != NULL || file_path[0] == '/') {
        return UTILITY_ERROR_INVALID_INPUT;
    }
    dlen = strlen(dest_dir);
    flen = strlen(file_path);
    if (dlen + 1 + flen >= sizeof(full_path)) {
        return UTILITY_ERROR_BUFFER_OVERFLOW;
    }
    memcpy(full_path, dest_dir, dlen);
    full_path[dlen] = '/';
    memcpy(full_path + dlen + 1, file_path, flen + 1);

    f = fopen(full_path, "wb");
    if (!f) {
        return UTILITY_ERROR;
    }
    if (size > 0 && data) {
        if (fwrite(data, 1, size, f) != size) {
            fclose(f);
            return UTILITY_ERROR;
        }
    }
    fclose(f);
    return UTILITY_SUCCESS;
}
