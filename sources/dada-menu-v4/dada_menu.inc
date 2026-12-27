/*
 * dada-menu: boot menu, UFS payload loader (XNUP at 4 MiB of recovery_a /
 * boot_b), A/B slot detection/maintenance/switch, and read-only SPMI button
 * observer for Xiaomi 15 (dada).
 *
 * Included from loader.c after the USB command server and before efi_main().
 * Block writes happen only in dada_slot_maintain_current() and
 * dada_slot_switch_to_android(), and only to the primary/backup GPT headers
 * and entries of LUN 4 (boot_a's unit) and LUN 0 (super's unit). No partition
 * data (boot, EFS, recovery, LUN 5, ...) is ever written.
 */
#include "ui_font_private.h"

/* ------------------------------------------------------------------------ */
/* Read-only UFS XNUP payload at offset 4 MiB                               */

#define UFS_PAYLOAD_OFFSET  0x400000ULL
#define DADA_MENU_BG        0x000d0d0fu

enum {
	DADA_MENU_BOOT_IOS = 1,
	DADA_MENU_REBOOT_ANDROID = 2,
	DADA_MENU_FASTBOOT = 3,
};

static int
dada_probe_ufs_payload(char *found_part, uint32_t *found_size)
{
	static const char *const names[2] = { "recovery_a", "boot_b" };

	if (found_part != NULL) {
		found_part[0] = 0;
	}
	if (found_size != NULL) {
		*found_size = 0;
	}
	for (int i = 0; i < 2; i++) {
		efi_block_io *bio = partition_named(names[i]);
		uint64_t bs, part_bytes, total;
		uint32_t magic = 0, decl_len = 0;

		if (bio == NULL || bio->media == NULL) {
			continue;
		}
		bs = bio->media->block_size;
		if (bs < 512 || bs > sizeof(ufs_buffer) || (UFS_PAYLOAD_OFFSET % bs) != 0) {
			continue;
		}
		/* one block only, read only */
		if (EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, UFS_PAYLOAD_OFFSET / bs, bs, ufs_buffer))) {
			continue;
		}
		flush_dcache((uint64_t)(uintptr_t)ufs_buffer, (uint64_t)(uintptr_t)ufs_buffer + bs);
		memcpy(&magic, ufs_buffer, 4);
		memcpy(&decl_len, ufs_buffer + 4, 4);
		if (magic != PAYLOAD_MAGIC) {
			continue;
		}
		if (decl_len < 32) {
			continue;
		}
		total = (uint64_t)decl_len + 8ULL;
		if (total > PAYLOAD_MAX_SIZE - 0x100000ULL) {
			continue;
		}
		part_bytes = (bio->media->last_block + 1ULL) * bs;
		if (UFS_PAYLOAD_OFFSET + total > part_bytes) {
			continue;
		}
		if (found_part != NULL) {
			int k = 0;
			while (k < 39 && names[i][k] != 0) {
				found_part[k] = names[i][k];
				k++;
			}
			found_part[k] = 0;
		}
		if (found_size != NULL) {
			*found_size = (uint32_t)total;
		}
		print("ufs payload: %s@4MB %d bytes\n", names[i], total);
		return 1;
	}
	return 0;
}

static int
dada_load_ufs_payload(const char *part_name, uint32_t total_len)
{
	efi_block_io *bio = partition_named(part_name);
	uint64_t bs, bytes, part_bytes, off = 0;
	struct payload_info pi;

	if (bio == NULL || bio->media == NULL || total_len == 0) {
		return 0;
	}
	bs = bio->media->block_size;
	if (bs < 512 || (UFS_PAYLOAD_OFFSET % bs) != 0) {
		return 0;
	}
	bytes = ((uint64_t)total_len + bs - 1) / bs * bs;
	if (bytes > PAYLOAD_MAX_SIZE - 0x100000ULL) {
		return 0;
	}
	part_bytes = (bio->media->last_block + 1ULL) * bs;
	if (UFS_PAYLOAD_OFFSET + bytes > part_bytes) {
		return 0;
	}
	while (off < bytes) {
		uint64_t chunk = bytes - off;

		if (chunk > (1ULL << 20)) {
			chunk = 1ULL << 20;
		}
		chunk -= chunk % bs;
		if (chunk == 0) {
			chunk = bs;
		}
		if (EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, (UFS_PAYLOAD_OFFSET + off) / bs, chunk,
		    (uint8_t *)(uintptr_t)(PAYLOAD_BASE + off)))) {
			memset((void *)(uintptr_t)PAYLOAD_BASE, 0, 8);
			return 0;
		}
		off += chunk;
		wdt_pet();
	}
	flush_dcache((uint64_t)(uintptr_t)PAYLOAD_BASE, (uint64_t)(uintptr_t)PAYLOAD_BASE + bytes);
	if (!parse_payload(&pi, 0) || pi.kernel == NULL) {
		memset((void *)(uintptr_t)PAYLOAD_BASE, 0, 8);
		return 0;
	}
	return 1;
}

/* ------------------------------------------------------------------------ */
/* A/B slot detection, GPT maintenance and "switch back to Android"         */
/*                                                                          */
/* Ported from the K90 loader (loader_slots.inc, loader_06b_android_slot.inc)*/
/* Only the GPT headers/entries of LUN 4 (boot_a's unit) and LUN 0 (super's  */
/* unit) are ever written, and only when the partition entries CRC changes.  */

static char dada_loader_slot;          /* 'a', 'b' or 0 (not identified) */
static char dada_android_slot;         /* the other slot, or 0 */

static int
dada_part_has_xnup(const char *name)
{
	efi_block_io *bio = partition_named(name);
	uint64_t bs;
	uint32_t magic = 0, decl_len = 0;

	if (bio == NULL || bio->media == NULL) {
		return 0;
	}
	bs = bio->media->block_size;
	if (bs < 512 || bs > sizeof(ufs_buffer) || (UFS_PAYLOAD_OFFSET % bs) != 0) {
		return 0;
	}
	/* one block only, read only */
	if (EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, UFS_PAYLOAD_OFFSET / bs, bs, ufs_buffer))) {
		return 0;
	}
	flush_dcache((uint64_t)(uintptr_t)ufs_buffer, (uint64_t)(uintptr_t)ufs_buffer + bs);
	memcpy(&magic, ufs_buffer, 4);
	memcpy(&decl_len, ufs_buffer + 4, 4);
	return magic == PAYLOAD_MAGIC && decl_len >= 32;
}

/* Only a unique XNUP side selects slots; otherwise never touch any GPT. */
static void
dada_slot_detect(void)
{
	int a = dada_part_has_xnup("boot_a");
	int b = dada_part_has_xnup("boot_b");

	dada_loader_slot = 0;
	dada_android_slot = 0;
	if (a && !b) {
		dada_loader_slot = 'a';
		dada_android_slot = 'b';
	} else if (b && !a) {
		dada_loader_slot = 'b';
		dada_android_slot = 'a';
	}
	print("dada slot: boot_a=%d boot_b=%d loader=%s android=%s\n", (uint64_t)a, (uint64_t)b,
	    dada_loader_slot == 'a' ? "a" : (dada_loader_slot == 'b' ? "b" : "none"),
	    dada_android_slot == 'a' ? "a" : (dada_android_slot == 'b' ? "b" : "none"));
}

/*
 * Whole-disk BlockIo of the unit that holds partition `part_name`, checked to
 * be the expected LUN when the device path reports one. Never returns a
 * partition handle (media->logical must be 0).
 */
static efi_block_io *
dada_unit_bio_for_part(const char *part_name, uint8_t want_lun)
{
	uint16_t unit = 0xffff;
	uint8_t part_lun = 0xff;

	for (uint32_t i = 0; i < block_shared.parts && i < BLOCK_MAX_PARTS; i++) {
		struct loader_block_part *bp = &block_shared.part[i];

		if (!(bp->flags & BLOCK_PART_UNIT) && str_eq(bp->name, part_name)) {
			unit = bp->unit;
			part_lun = bp->lun;
			break;
		}
	}
	if (unit == 0xffff) {
		return NULL;
	}
	if (part_lun != 0xff && part_lun != want_lun) {
		return NULL;
	}
	for (uint32_t i = 0; i < block_shared.parts && i < BLOCK_MAX_PARTS; i++) {
		struct loader_block_part *bp = &block_shared.part[i];
		efi_block_io *bio;

		if (!(bp->flags & BLOCK_PART_UNIT) || bp->unit != unit) {
			continue;
		}
		if (bp->lun != 0xff && bp->lun != want_lun) {
			return NULL;
		}
		bio = block_bios[i];
		if (bio == NULL || bio->media == NULL || bio->media->logical || bio->media->block_size < 512 ||
		    bio->media->block_size > sizeof(ufs_buffer)) {
			return NULL;
		}
		return bio;
	}
	return NULL;
}

static uint8_t *
gpt_find_entry(uint8_t *entries, uint32_t num_entries, uint32_t entry_size, const char *name)
{
	for (uint32_t i = 0; i < num_entries; i++) {
		uint8_t *e = entries + (uint64_t)i * entry_size;
		const uint8_t *n = e + 56;
		unsigned k = 0;

		while (name[k] != 0 && n[k * 2] == (uint8_t)name[k] && n[k * 2 + 1] == 0) {
			k++;
		}
		if (name[k] == 0 && n[k * 2] == 0 && n[k * 2 + 1] == 0) {
			return e;
		}
	}
	return NULL;
}

static uint32_t
gpt_swap_ab_type_guids(uint8_t *entries, uint32_t num_entries, uint32_t entry_size, char target_slot)
{
	/* Qualcomm inactive slot PartitionTypeGUID: 77036cd4-03d5-42bb-8ed1-37e5a88baa34 */
	static const uint8_t inactive_guid[16] = {
		0xd4, 0x6c, 0x03, 0x77, 0xd5, 0x03, 0xbb, 0x42,
		0x8e, 0xd1, 0x37, 0xe5, 0xa8, 0x8b, 0xaa, 0x34
	};
	uint32_t swapped = 0;

	for (uint32_t i = 0; i < num_entries; i++) {
		uint8_t *ei = entries + (uint64_t)i * entry_size;
		const uint8_t *pi = ei + 56;
		uint32_t len = 0;

		while (len < 35 && (pi[len * 2] != 0 || pi[len * 2 + 1] != 0)) {
			len++;
		}
		if (len < 3 || pi[(len - 2) * 2] != '_' || pi[(len - 2) * 2 + 1] != 0 ||
		    pi[(len - 1) * 2] != 'a' || pi[(len - 1) * 2 + 1] != 0) {
			continue;
		}
		for (uint32_t j = 0; j < num_entries; j++) {
			uint8_t *ej = entries + (uint64_t)j * entry_size;
			const uint8_t *pj = ej + 56;

			if (pj[len * 2] != 0 || pj[len * 2 + 1] != 0 ||
			    pj[(len - 2) * 2] != '_' || pj[(len - 2) * 2 + 1] != 0 ||
			    pj[(len - 1) * 2] != 'b' || pj[(len - 1) * 2 + 1] != 0) {
				continue;
			}
			if (memcmp(pi, pj, (len - 2) * 2) == 0) {
				uint8_t *et = (target_slot == 'b') ? ej : ei;
				uint8_t *eo = (target_slot == 'b') ? ei : ej;

				/* Only swap A/B pairs where the target slot currently holds the inactive GUID. */
				if (memcmp(et, inactive_guid, 16) == 0 && memcmp(eo, inactive_guid, 16) != 0) {
					uint8_t tmp[16];
					int is_boot;

					memcpy(tmp, ei, 16);
					memcpy(ei, ej, 16);
					memcpy(ej, tmp, 16);
					swapped++;
					is_boot = (len == 6 && pi[0] == 'b' && pi[2] == 'o' && pi[4] == 'o' && pi[6] == 't');
					uint64_t keep_t = *(uint64_t *)(et + 48) & 0x1000000000000001ULL;
					uint64_t keep_o = *(uint64_t *)(eo + 48) & 0x1000000000000001ULL;

					*(uint64_t *)(et + 48) = is_boot ? 0x006f000000000000ULL : (keep_t | 0x007f000000000000ULL);
					*(uint64_t *)(eo + 48) = is_boot ? 0x006a000000000000ULL : (keep_o | 0x00c4000000000000ULL);
				}
				break;
			}
		}
	}
	return swapped;
}

static efi_status
dada_safe_read_blocks(efi_block_io *bio, uint64_t lba, uint64_t count, uint32_t bs, void *buf)
{
	efi_status s = bio->read_blocks(bio, bio->media->media_id, lba, count * bs, buf);

	if (!EFI_ERROR(s)) {
		flush_dcache((uint64_t)(uintptr_t)buf, (uint64_t)(uintptr_t)buf + count * bs);
	}
	return s;
}

static efi_status
dada_safe_write_blocks(efi_block_io *bio, uint64_t lba, uint64_t count, uint32_t bs, void *buf)
{
	clean_dcache((uint64_t)(uintptr_t)buf, (uint64_t)(uintptr_t)buf + count * bs);
	return bio->write_blocks(bio, bio->media->media_id, lba, count * bs, buf);
}

/* backup entries -> backup header -> flush -> primary entries -> primary header -> flush */
static int
gpt_write_slot_entries(efi_block_io *bio, uint8_t *header, uint64_t num_blocks, uint32_t entries_crc)
{
	uint32_t bs = bio->media->block_size;
	uint32_t media_id = bio->media->media_id;
	uint32_t hdr_size = *(uint32_t *)(header + 12);
	uint64_t entries_lba = *(uint64_t *)(header + 72);
	uint64_t backup_lba = *(uint64_t *)(header + 32);
	uint64_t backup_entries_lba = backup_lba - num_blocks;
	static uint8_t backup[4096] __attribute__((aligned(4096)));

	*(uint32_t *)(header + 88) = entries_crc;
	*(uint32_t *)(header + 16) = 0;
	*(uint32_t *)(header + 16) = ufs_crc32(header, hdr_size);
	memcpy(backup, header, bs);
	*(uint64_t *)(backup + 24) = backup_lba;
	*(uint64_t *)(backup + 32) = 1;
	*(uint64_t *)(backup + 72) = backup_entries_lba;
	*(uint32_t *)(backup + 16) = 0;
	*(uint32_t *)(backup + 16) = ufs_crc32(backup, hdr_size);

	/* A retry uses the primary entries and their CRC to detect an interrupted update. */
	return !EFI_ERROR(dada_safe_write_blocks(bio, backup_entries_lba, num_blocks, bs, ufs_buffer)) &&
	    !EFI_ERROR(bio->write_blocks(bio, media_id, backup_lba, bs, backup)) &&
	    !EFI_ERROR(bio->flush_blocks(bio)) &&
	    !EFI_ERROR(dada_safe_write_blocks(bio, entries_lba, num_blocks, bs, ufs_buffer)) &&
	    !EFI_ERROR(bio->write_blocks(bio, media_id, 1, bs, header)) &&
	    !EFI_ERROR(bio->flush_blocks(bio));
}

static int
dada_gpt_apply_slot(efi_block_io *bio, char target_slot, int has_boot)
{
	static uint8_t header[4096] __attribute__((aligned(4096)));
	uint32_t bs, header_size, num_entries, entry_size, entries_crc, swapped;
	uint64_t backup_lba, first_usable, last_usable, entries_lba, total_bytes, num_blocks;

	if (!bio || !bio->media) {
		return 0;
	}
	bs = bio->media->block_size;
	if (bs < 512 || bs > sizeof(header) ||
	    EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, 1, bs, header)) ||
	    memcmp(header, "EFI PART", 8) != 0) {
		return 0;
	}
	header_size = *(uint32_t *)(header + 12);
	backup_lba = *(uint64_t *)(header + 32);
	first_usable = *(uint64_t *)(header + 40);
	last_usable = *(uint64_t *)(header + 48);
	entries_lba = *(uint64_t *)(header + 72);
	num_entries = *(uint32_t *)(header + 80);
	entry_size = *(uint32_t *)(header + 84);
	total_bytes = (uint64_t)num_entries * entry_size;
	if (header_size < 92 || header_size > bs || entry_size < 128 || entry_size % 8 ||
	    total_bytes == 0 || total_bytes > sizeof(ufs_buffer)) {
		return 0;
	}
	num_blocks = (total_bytes + bs - 1) / bs;
	if (num_blocks * bs > sizeof(ufs_buffer) || entries_lba < 2 ||
	    entries_lba > first_usable || first_usable - entries_lba < num_blocks ||
	    last_usable < first_usable || backup_lba > bio->media->last_block ||
	    backup_lba <= last_usable || backup_lba - last_usable <= num_blocks ||
	    EFI_ERROR(dada_safe_read_blocks(bio, entries_lba, num_blocks, bs, ufs_buffer))) {
		return 0;
	}
	swapped = gpt_swap_ab_type_guids(ufs_buffer, num_entries, entry_size, target_slot);
	if (has_boot) {
		uint8_t *boot_a = gpt_find_entry(ufs_buffer, num_entries, entry_size, "boot_a");
		uint8_t *boot_b = gpt_find_entry(ufs_buffer, num_entries, entry_size, "boot_b");

		if (!boot_a || !boot_b) {
			return 0;
		}
		*(uint64_t *)(boot_a + 48) = target_slot == 'a' ? 0x006f000000000000ULL : 0x006a000000000000ULL;
		*(uint64_t *)(boot_b + 48) = target_slot == 'b' ? 0x006f000000000000ULL : 0x006a000000000000ULL;
	}
	entries_crc = ufs_crc32(ufs_buffer, total_bytes);
	if (entries_crc != *(uint32_t *)(header + 88) &&
	    !gpt_write_slot_entries(bio, header, num_blocks, entries_crc)) {
		return 0;
	}
	if (EFI_ERROR(bio->flush_blocks(bio))) {
		return 0;
	}
	print("dada slot: LUN %d Slot %s GPT synchronized (swapped=%d)\n",
	    (uint64_t)(has_boot ? 4 : 0), target_slot == 'a' ? "a" : "b", (uint64_t)swapped);
	return 1;
}

static int
dada_slot_apply_active(char target_slot)
{
	efi_block_io *lun4, *lun0;

	if (target_slot != 'a' && target_slot != 'b') {
		return 0;
	}
	/* LUN 4: boot_a's unit; LUN 0: super's unit. Both must be whole-disk handles. */
	lun4 = dada_unit_bio_for_part("boot_a", 4);
	lun0 = dada_unit_bio_for_part("super", 0);
	if (lun4 == NULL || lun0 == NULL) {
		print("dada slot: whole-disk LUN4/LUN0 handle not found\n");
		return 0;
	}
	return dada_gpt_apply_slot(lun4, target_slot, 1) && dada_gpt_apply_slot(lun0, target_slot, 0);
}

static void
dada_slot_maintain_current(void)
{
	if (dada_loader_slot == 0) {
		return;
	}
	if (!dada_slot_apply_active(dada_loader_slot)) {
		print("dada slot: could not maintain loader GPT\n");
	}
}

/* Qualcomm UFSDxe exposes the Boot LUN independently of the GPT slot metadata. */
typedef struct dada_qcom_ufs_boot_lun {
	uint64_t revision;
	void *get_device_info;
	efi_status (EFIAPI *get)(struct dada_qcom_ufs_boot_lun *, uint32_t *lun);
	efi_status (EFIAPI *set)(struct dada_qcom_ufs_boot_lun *, uint32_t lun);
} dada_qcom_ufs_boot_lun;

static const char *
dada_slot_switch_to_android(void)
{
	static const efi_guid guid = { 0x85c1f7d2, 0xbce6, 0x4f31,
		{ 0x8f, 0x4d, 0xd3, 0x7e, 0x03, 0xd0, 0x5e, 0xaa } };
	dada_qcom_ufs_boot_lun *ufs = NULL;
	uint32_t lun = 0, target;

	if (dada_android_slot == 0) {
		return "Android slot not identified";
	}
	if (EFI_ERROR(BS->locate_protocol(&guid, NULL, (void **)&ufs)) ||
	    !ufs || ufs->revision <= 0x10002 || !ufs->get || !ufs->set) {
		return "UFS Boot LUN protocol unavailable";
	}
	target = dada_android_slot == 'a' ? 1 : 2;
	if (EFI_ERROR(ufs->get(ufs, &lun))) {
		return "UFS Boot LUN read failed";
	}
	if (!dada_slot_apply_active(dada_android_slot)) {
		return "Android slot GPT update failed";
	}
	if (lun != target) {
		if (EFI_ERROR(ufs->set(ufs, target))) {
			return "UFS Boot LUN update failed";
		}
		lun = 0;
		if (EFI_ERROR(ufs->get(ufs, &lun)) || lun != target) {
			return "UFS Boot LUN verification failed";
		}
	}
	print("dada slot: Android Boot LUN %d verified\n", (uint64_t)lun);
	return NULL;
}

/* ------------------------------------------------------------------------ */
/* Read-only SPMI v7 button observer (channel table 0x0c400000, observer    */
/* read port 0x0c440000). Never writes PMIC/core registers: only issues the */
/* observer READ opcode (13 / 1) and reads its result.                      */

#define DADA_SPMI_ARB_CORE   ((uintptr_t)0x0c400000ULL)
#define DADA_SPMI_ARB_OBSRV  ((uintptr_t)0x0c440000ULL)

struct dada_spmi_btn { int usable, live, last, down; };
struct dada_spmi_ctx {
	int pon_ch, pin_ch;
	struct dada_spmi_btn pwr, vol_up, vol_down;
};

static int
dada_spmi_obsrv_read(int ch, uint8_t reg, uint8_t *buf, uint32_t count)
{
	if (ch < 0 || count == 0 || count > 8) {
		return 0;
	}
	uintptr_t base = DADA_SPMI_ARB_OBSRV + (uintptr_t)0x20ULL * (uintptr_t)ch;
	uint32_t opc = (count > 4) ? 1u : 13u, status = 0;

	*(volatile uint32_t *)(base + 0x00) = (opc << 27) | (((uint32_t)reg & 0xffu) << 4) | (count - 1);
	for (int i = 0; i < 4000; i++) {
		status = *(volatile uint32_t *)(base + 0x08);
		if (status & 0x1u) {
			break;
		}
	}
	if (!(status & 0x1u) || (status & 0xeu)) {
		return 0;
	}
	uint32_t d[2] = { *(volatile uint32_t *)(base + 0x18),
		(count > 4) ? *(volatile uint32_t *)(base + 0x1c) : 0 };
	for (uint32_t i = 0; i < count; i++) {
		buf[i] = (uint8_t)(d[i / 4] >> (8 * (i % 4)));
	}
	return 1;
}

static void
dada_spmi_buttons_init(struct dada_spmi_ctx *ctx)
{
	uint32_t ver, channels;
	uint8_t id[2], rt = 0, cfg[8];

	memset(ctx, 0, sizeof(*ctx));
	ctx->pon_ch = -1;
	ctx->pin_ch = -1;
	if (SCREEN.base == 0 || SCREEN.base != platform_dada.fb_base) {
		return;
	}
	ver = *(volatile uint32_t *)(DADA_SPMI_ARB_CORE + 0x000);
	if (ver < 0x70000000u) {
		return;
	}
	channels = *(volatile uint32_t *)(DADA_SPMI_ARB_CORE + 0x004) & 0x7ffu;
	if (channels == 0 || channels > 1024) {
		channels = 1024;
	}
	for (uint32_t n = 0; n < channels; n++) {
		uint32_t map = *(volatile uint32_t *)(DADA_SPMI_ARB_CORE + (uintptr_t)0x2000ULL +
		    (uintptr_t)(4 * n));
		uint16_t ppid = (uint16_t)((map >> 8) & 0xfffu);

		if ((ppid == 0x013u || ppid == 0xC13u) && ctx->pon_ch < 0) {
			ctx->pon_ch = (int)n;
		}
		if (ppid == 0x18du && ctx->pin_ch < 0) {
			ctx->pin_ch = (int)n;
		}
	}
	if (ctx->pon_ch >= 0 && dada_spmi_obsrv_read(ctx->pon_ch, 0x04, id, 2) &&
	    id[0] == 0x01 && id[1] == 0x09 && dada_spmi_obsrv_read(ctx->pon_ch, 0x10, &rt, 1)) {
		ctx->pwr.usable = 1;
		ctx->pwr.last = (rt & 0x80u) != 0;
		ctx->pwr.live = !ctx->pwr.last;
		ctx->vol_down.usable = 1;
		ctx->vol_down.last = (rt & 0x40u) != 0;
		ctx->vol_down.live = !ctx->vol_down.last;
	}
	if (ctx->pin_ch >= 0 && dada_spmi_obsrv_read(ctx->pin_ch, 0x04, id, 2) &&
	    id[0] == 0x10 && id[1] >= 0x10 && id[1] <= 0x13 &&
	    dada_spmi_obsrv_read(ctx->pin_ch, 0x40, cfg, 8) &&
	    (cfg[0] & 3u) == 0 && (cfg[2] & 7u) < 4 && (cfg[6] & 0x80u) != 0 &&
	    dada_spmi_obsrv_read(ctx->pin_ch, 0x10, &rt, 1)) {
		ctx->vol_up.usable = 1;
		ctx->vol_up.last = (rt & 0x01u) == 0;
		ctx->vol_up.live = !ctx->vol_up.last;
	}
	print("menu: spmi buttons pon_ch=%d(usable=%d) pin_ch=%d(usable=%d)\n",
	    (uint64_t)ctx->pon_ch, (uint64_t)ctx->vol_down.usable,
	    (uint64_t)ctx->pin_ch, (uint64_t)ctx->vol_up.usable);
}

static int
dada_spmi_btn_edge(struct dada_spmi_btn *b, int pressed)
{
	int steady = (pressed == b->last);

	b->last = pressed;
	if (!b->usable || !steady) {
		return 0;
	}
	if (!b->live) {
		if (!pressed) {
			b->live = 1;
		}
		return 0;
	}
	if (pressed == b->down) {
		return 0;
	}
	b->down = pressed;
	return pressed ? 1 : 0;
}

/* PMK8550 SID 0 SDAM 0x7148 selects LK Fastboot on cold reset (SM8750). */
static int
dada_spmi_reboot_lk_prepare(void)
{
	uint32_t channels, status = 0;

	if (SCREEN.base != platform_dada.fb_base) {
		return 0;
	}
	if (*(volatile uint32_t *)(DADA_SPMI_ARB_CORE + 0x000) < 0x70000000u) {
		return 0;
	}
	channels = *(volatile uint32_t *)(DADA_SPMI_ARB_CORE + 0x004) & 0x7ffu;
	if (channels == 0 || channels > 1024) {
		channels = 1024;
	}
	for (uint32_t n = 0; n < channels; n++) {
		uint32_t map = *(volatile uint32_t *)(DADA_SPMI_ARB_CORE + (uintptr_t)0x2000ULL +
		    (uintptr_t)(4 * n));
		uint8_t orig = 0, readback = 0;
		uintptr_t wbase;

		if (((map >> 8) & 0xfffu) != 0x071u) {
			continue;
		}
		if ((*(volatile uint32_t *)(DADA_SPMI_ARB_CORE + (uintptr_t)0x2d000ULL +
		    (uintptr_t)(4 * n)) & 0x7u) != 0) {
			continue;
		}
		if (!dada_spmi_obsrv_read((int)n, 0x48, &orig, 1)) {
			return 0;
		}
		wbase = (uintptr_t)0x0c500000ULL + (uintptr_t)0x1000ULL * n;
		*(volatile uint32_t *)(wbase + 0x10) = (uint32_t)((orig & 1u) | 4u);
		*(volatile uint32_t *)(wbase + 0x00) = 0x48u << 4;
		for (int i = 0; i < 4000; i++) {
			status = *(volatile uint32_t *)(wbase + 0x08);
			if (status & 0x1u) {
				break;
			}
		}
		if (!(status & 0x1u) || (status & 0xeu)) {
			return 0;
		}
		return dada_spmi_obsrv_read((int)n, 0x48, &readback, 1) &&
		    readback == (uint8_t)((orig & 1u) | 4u);
	}
	return 0;
}

/* ------------------------------------------------------------------------ */
/* EL1 MMIO mapping + SM8750 MDSS/DPU/DSI0 OLED display wake                */

static int
dada_mmu_find_device_mair(uint64_t mair)
{
	for (int i = 0; i < 8; i++) {
		if (((mair >> (i * 8)) & 0xffULL) == 0x00ULL) {
			return i;
		}
	}
	for (int i = 0; i < 8; i++) {
		if (((mair >> (i * 8)) & 0xffULL) == 0x04ULL) {
			return i;
		}
	}
	return -1;
}

static int
dada_mmu_map_mmio(uint64_t pa, int map_2m)
{
	static int logged_regs = 0;
	uint64_t sctlr = READ_SYSREG(SCTLR_EL1);
	uint64_t ttbr0 = READ_SYSREG(TTBR0_EL1);
	uint64_t tcr = READ_SYSREG(TCR_EL1);
	uint64_t mair = READ_SYSREG(MAIR_EL1);
	uint64_t tg0 = (tcr >> 14) & 3ULL;
	uint64_t t0sz = tcr & 0x3fULL;
	int mair_idx = dada_mmu_find_device_mair(mair);

	if (!logged_regs) {
		logged_regs = 1;
		print("menu: mmu sctlr=%x ttbr0=%x tcr=%x mair=%x idx=%d\n",
		    sctlr, ttbr0, tcr, mair, (uint64_t)(mair_idx < 0 ? 99 : mair_idx));
	}
	if ((sctlr & 1ULL) == 0) {
		return 1;
	}
	if (tg0 != 0 || mair_idx < 0) {
		print("menu: mmu unsupported tg0=%d mair_idx=%d\n", tg0, (uint64_t)(mair_idx < 0 ? 99 : mair_idx));
		return 0;
	}
	uint64_t *tbl = (uint64_t *)(uintptr_t)(ttbr0 & 0x0000FFFFFFFFF000ULL);
	if (tbl == NULL) {
		return 0;
	}
	if (t0sz >= 16 && t0sz <= 24) {
		uint64_t e0 = tbl[(pa >> 39) & 0x1ffULL];
		if ((e0 & 3ULL) != 3ULL) {
			print("menu: mmu L0[%d]=%x not table\n", (pa >> 39) & 0x1ffULL, e0);
			return 0;
		}
		tbl = (uint64_t *)(uintptr_t)(e0 & 0x0000FFFFFFFFF000ULL);
	} else if (t0sz < 25 || t0sz > 33) {
		print("menu: mmu unsupported t0sz=%d\n", t0sz);
		return 0;
	}

	uint64_t idx1 = (pa >> 30) & 0x1ffULL;
	uint64_t e1 = tbl[idx1];
	if ((e1 & 3ULL) == 1ULL) {
		print("menu: mmu pa=%x already L1 1G=%x\n", pa, e1);
		return 1;
	}
	if (e1 == 0) {
		uint64_t new_pa = 0;
		if (EFI_ERROR(BS->allocate_pages(AllocateAnyPages, EfiLoaderData, 1, &new_pa))) {
			return 0;
		}
		memset((void *)(uintptr_t)new_pa, 0, 4096);
		clean_dcache(new_pa, new_pa + 4096);
		tbl[idx1] = new_pa | 3ULL;
		clean_dcache((uint64_t)(uintptr_t)&tbl[idx1], (uint64_t)(uintptr_t)&tbl[idx1] + 8);
		e1 = tbl[idx1];
	}
	if ((e1 & 3ULL) != 3ULL) {
		print("menu: mmu L1[%d]=%x bad\n", idx1, e1);
		return 0;
	}
	tbl = (uint64_t *)(uintptr_t)(e1 & 0x0000FFFFFFFFF000ULL);

	uint64_t idx2 = (pa >> 21) & 0x1ffULL;
	uint64_t e2 = tbl[idx2];
	uint64_t attr = ((uint64_t)mair_idx << 2) | (1ULL << 10) | (1ULL << 53) | (1ULL << 54);
	if ((e2 & 3ULL) == 1ULL) {
		print("menu: mmu pa=%x already L2 2M=%x\n", pa, e2);
		return 1;
	}
	if (map_2m && e2 == 0) {
		tbl[idx2] = (pa & ~0x1FFFFFULL) | attr | 1ULL;
		clean_dcache((uint64_t)(uintptr_t)&tbl[idx2], (uint64_t)(uintptr_t)&tbl[idx2] + 8);
		__asm__ volatile ("dsb ishst; tlbi vmalle1; dsb ish; isb" : : : "memory");
		print("menu: mmu pa=%x mapped L2 2M=%x\n", pa, tbl[idx2]);
		return 1;
	}
	if (!map_2m && e2 == 0) {
		uint64_t new_pa = 0;
		if (EFI_ERROR(BS->allocate_pages(AllocateAnyPages, EfiLoaderData, 1, &new_pa))) {
			return 0;
		}
		memset((void *)(uintptr_t)new_pa, 0, 4096);
		clean_dcache(new_pa, new_pa + 4096);
		tbl[idx2] = new_pa | 3ULL;
		clean_dcache((uint64_t)(uintptr_t)&tbl[idx2], (uint64_t)(uintptr_t)&tbl[idx2] + 8);
		e2 = tbl[idx2];
	}
	if ((e2 & 3ULL) == 3ULL) {
		uint64_t *l3 = (uint64_t *)(uintptr_t)(e2 & 0x0000FFFFFFFFF000ULL);
		if (map_2m) {
			uint64_t base2m = pa & ~0x1FFFFFULL;
			uint64_t filled = 0;
			for (uint64_t i = 0; i < 512; i++) {
				if (l3[i] == 0) {
					l3[i] = (base2m + (i << 12)) | attr | 3ULL;
					filled++;
				}
			}
			clean_dcache((uint64_t)(uintptr_t)l3, (uint64_t)(uintptr_t)(l3 + 512));
			__asm__ volatile ("dsb ishst; tlbi vmalle1; dsb ish; isb" : : : "memory");
			print("menu: mmu pa=%x mapped L3 2M filled=%d\n", pa, filled);
		} else {
			uint64_t idx3 = (pa >> 12) & 0x1ffULL;
			if (l3[idx3] == 0) {
				l3[idx3] = (pa & ~0xFFFULL) | attr | 3ULL;
				clean_dcache((uint64_t)(uintptr_t)&l3[idx3], (uint64_t)(uintptr_t)&l3[idx3] + 8);
				__asm__ volatile ("dsb ishst; tlbi vmalle1; dsb ish; isb" : : : "memory");
			}
			print("menu: mmu pa=%x L3[%d]=%x\n", pa, idx3, l3[idx3]);
		}
		return 1;
	}
	print("menu: mmu L2[%d]=%x bad\n", idx2, e2);
	return 0;
}

static inline uint32_t
dada_mmio_rd32(uint64_t pa)
{
	return *(volatile uint32_t *)(uintptr_t)pa;
}

static inline void
dada_mmio_wr32(uint64_t pa, uint32_t val)
{
	*(volatile uint32_t *)(uintptr_t)pa = val;
	__asm__ volatile ("dsb sy" : : : "memory");
}

static int
dada_disp_branch_on(uint64_t pa, const char *name)
{
	uint32_t was = dada_mmio_rd32(pa);
	uint32_t now;

	if ((was & 1u) == 0) {
		dada_mmio_wr32(pa, was | 1u);
	}
	for (int i = 0; i < 200 && (dada_mmio_rd32(pa) >> 31) != 0; i++) {
		BS->stall(5);
	}
	now = dada_mmio_rd32(pa);
	print("menu: clk %s %x->%x\n", name, (uint64_t)was, (uint64_t)now);
	return ((now >> 31) == 0) || ((now & 2u) != 0);
}

#define DADA_DSI0_PHYS          0x0ae94000ULL
#define DADA_DSI_CTRL           0x004
#define DADA_DSI_STATUS         0x008
#define DADA_DSI_FIFO_STATUS    0x00c
#define DADA_DSI_DMA_CTRL       0x03c
#define DADA_DSI_DMA_CMD_LEN    0x04c
#define DADA_DSI_RDBK_DATA0     0x06c
#define DADA_DSI_TRIG_CTRL      0x084
#define DADA_DSI_DMA_SW_TRIG    0x090
#define DADA_DSI_TIMEOUT_STATUS 0x0c0
#define DADA_DSI_INT_CTRL       0x110
#define DADA_DSI_TPG_CTRL       0x15c
#define DADA_DSI_TPG_FIFO       0x17c
#define DADA_DSI_TPG_FIFO_RST   0x1ec
#define DADA_DSI_REG_390        0x390

static const char *
dada_dcs_send(const uint32_t *words, unsigned n, uint32_t length)
{
	uint32_t dma, reg390, saved, enables;
	unsigned polls;

	if ((dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_CTRL) & 5u) != 5u) {
		return "dsi_off";
	}
	if (dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_TPG_CTRL) != 0) {
		return "tpg_busy";
	}
	for (polls = 0; dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_STATUS) & 2u; polls++) {
		if (polls >= 200u) {
			return "dma_busy";
		}
		BS->stall(100);
	}
	dma = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_DMA_CTRL);
	reg390 = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_REG_390);
	saved = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_DMA_CMD_LEN);
	enables = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_INT_CTRL) & 0xa222aa02u;

	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_INT_CTRL, enables | 1u);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_TPG_CTRL, 0x30006u);
	for (unsigned i = 0; i < n; i++) {
		dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_TPG_FIFO, words[i]);
	}
	if (n & 1u) {
		dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_TPG_FIFO, 0);
	}
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_DMA_CTRL, (dma & ~0xc4000000u) | (1u << 28));
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_REG_390, reg390 & ~2u);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_DMA_CMD_LEN, length);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_DMA_SW_TRIG, 1u);

	for (polls = 0; !(dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_INT_CTRL) & 1u); polls++) {
		if (polls >= 90u) {
			return "no_dma_done";
		}
		BS->stall(polls < 40u ? 50 : 1000);
	}
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_INT_CTRL, enables | 1u);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_TPG_CTRL, 0);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_TPG_FIFO_RST, 1u);
	BS->stall(2);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_TPG_FIFO_RST, 0);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_DMA_CTRL, dma);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_REG_390, reg390);
	dada_mmio_wr32(DADA_DSI0_PHYS + DADA_DSI_DMA_CMD_LEN, saved);
	return NULL;
}

static int32_t
dada_dcs_read(uint8_t cmd, const char **err_out)
{
	static const uint32_t maxret = 0x80370002u;
	uint32_t read_pkt = 0xa0060000u | (uint32_t)cmd;
	const char *why;
	uint32_t d0, type;

	why = dada_dcs_send(&maxret, 1, 4);
	if (why == NULL) {
		why = dada_dcs_send(&read_pkt, 1, 4);
	}
	if (why != NULL) {
		if (err_out != NULL) {
			*err_out = why;
		}
		return -1;
	}
	BS->stall(200);
	d0 = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_RDBK_DATA0);
	type = d0 >> 24;
	if (type == 0x22u) {
		return (int32_t)((d0 >> 8) & 0xffffu);
	}
	if (type == 0x21u) {
		return (int32_t)((d0 >> 16) & 0xffu);
	}
	return -1;
}

static void
dada_display_wake(int force)
{
	static int woken = 0;

	if (SCREEN.base == 0 || SCREEN.base != platform_dada.fb_base) {
		return;
	}
	if (woken && !force) {
		return;
	}
	woken = 1;

	if (!dada_mmu_map_mmio(0x00127000ULL, 0) || !dada_mmu_map_mmio(0x0AE00000ULL, 1)) {
		print("menu: disp mmu map failed\n");
		return;
	}
	if (!dada_disp_branch_on(0x00127004ULL, "gcc_disp_ahb")) {
		print("menu: disp gcc_disp_ahb failed\n");
		return;
	}
	uint32_t gdsc = dada_mmio_rd32(0x0AF09000ULL);
	print("menu: disp gdsc=%x\n", (uint64_t)gdsc);
	if ((gdsc >> 31) == 0) {
		print("menu: disp gdsc OFF, abort\n");
		return;
	}
	int ok_ahb = dada_disp_branch_on(0x0AF080B0ULL, "disp_ahb");
	(void)dada_disp_branch_on(0x0AF0C004ULL, "disp_nongdsc_ahb");
	(void)dada_disp_branch_on(0x0AF0A028ULL, "disp_ahb1");
	int ok_mdp = dada_disp_branch_on(0x0AF08010ULL, "disp_mdp");
	(void)dada_disp_branch_on(0x0AF08030ULL, "disp_vsync");
	if (!ok_ahb || !ok_mdp) {
		print("menu: disp core clk failed ahb=%d mdp=%d\n", (uint64_t)ok_ahb, (uint64_t)ok_mdp);
		return;
	}

	uint32_t mdss_ver = dada_mmio_rd32(0x0AE00000ULL);
	uint32_t dpu_ver = dada_mmio_rd32(0x0AE01000ULL);
	uint32_t vig0 = dada_mmio_rd32(0x0AE05014ULL);
	uint32_t vig1 = dada_mmio_rd32(0x0AE07014ULL);
	uint32_t ctl0_intf = dada_mmio_rd32(0x0AE160F4ULL);
	uint32_t ctl0_flush = dada_mmio_rd32(0x0AE16018ULL);
	uint32_t intf1_te = dada_mmio_rd32(0x0AE36288ULL);
	uint32_t intf1_ar = dada_mmio_rd32(0x0AE362B4ULL);
	uint32_t f0 = dada_mmio_rd32(0x0AE360ACULL);
	BS->stall(50000);
	uint32_t f1 = dada_mmio_rd32(0x0AE360ACULL);

	uint32_t dsi_ver = dada_mmio_rd32(DADA_DSI0_PHYS + 0x000);
	uint32_t dsi_ctrl = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_CTRL);
	uint32_t dsi_stat = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_STATUS);
	uint32_t dsi_trig = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_TRIG_CTRL);
	uint32_t dsi_tpg = dada_mmio_rd32(DADA_DSI0_PHYS + DADA_DSI_TPG_CTRL);

	print("menu: dpu mdss=%x dpu=%x vig0=%x vig1=%x ctl0_intf=%x flush=%x\n",
	    (uint64_t)mdss_ver, (uint64_t)dpu_ver, (uint64_t)vig0, (uint64_t)vig1,
	    (uint64_t)ctl0_intf, (uint64_t)ctl0_flush);
	print("menu: intf1 te=%x ar=%x f0=%d f1=%d dsi ver=%x ctrl=%x stat=%x trig=%x tpg=%x\n",
	    (uint64_t)intf1_te, (uint64_t)intf1_ar, (uint64_t)f0, (uint64_t)f1,
	    (uint64_t)dsi_ver, (uint64_t)dsi_ctrl, (uint64_t)dsi_stat, (uint64_t)dsi_trig, (uint64_t)dsi_tpg);

	int kicked = 0;
	if ((intf1_ar & 0x80000000u) == 0) {
		dada_mmio_wr32(0x0AE362B4ULL, (intf1_ar != 0 ? intf1_ar : 1u) | 0x80000000u);
		kicked = 1;
	}
	if (vig0 >= 0xFC900000u && vig0 < 0xFF300000u) {
		uint32_t diff = (vig1 >= vig0 && vig1 < vig0 + 0x4000u) ? (vig1 - vig0) : 0;
		dada_mmio_wr32(0x0AE05014ULL, 0xFC800000u);
		if (diff != 0) {
			dada_mmio_wr32(0x0AE07014ULL, 0xFC800000u + diff);
		}
		kicked = 1;
	}
	if (kicked || f1 == f0) {
		dada_mmio_wr32(0x0AE16018ULL, (1u << 0) | (1u << 1) | (1u << 17));
		dada_mmio_wr32(0x0AE1601CULL, 1u);
	}

	if ((dsi_ver >> 16) == 0x2009u && (dsi_ctrl & 5u) == 5u &&
	    (dsi_trig & 0xfu) == 4u && dsi_tpg == 0) {
		const char *err = NULL;
		int32_t pwr = dada_dcs_read(0x0au, &err);
		int32_t bl0 = (err == NULL) ? dada_dcs_read(0x52u, &err) : -1;
		uint32_t target = 800u;
		uint32_t words[2];
		words[0] = 0xc0390003u;
		words[1] = 0xff000000u | ((target & 0xffu) << 16) | (((target >> 8) & 0xffu) << 8) | 0x51u;
		if (err == NULL) {
			err = dada_dcs_send(words, 2, 8);
		}
		BS->stall(50000);
		int32_t bl1 = (err == NULL) ? dada_dcs_read(0x52u, &err) : -1;
		uint32_t f2 = dada_mmio_rd32(0x0AE360ACULL);
		print("menu: dcs pwr=%x bl0=%d bl1=%d f2=%d kicked=%d err=%s\n",
		    (uint64_t)(pwr < 0 ? 0xffffu : (uint32_t)pwr),
		    (uint64_t)(bl0 < 0 ? 0xffffu : (uint32_t)bl0),
		    (uint64_t)(bl1 < 0 ? 0xffffu : (uint32_t)bl1),
		    (uint64_t)f2, (uint64_t)kicked, err != NULL ? err : "none");
	} else {
		uint32_t f2 = dada_mmio_rd32(0x0AE360ACULL);
		print("menu: dcs skipped (dsi state mismatch) f2=%d kicked=%d\n",
		    (uint64_t)f2, (uint64_t)kicked);
	}
}

/* ------------------------------------------------------------------------ */
/* Menu drawing helpers                                                     */

static void
dada_menu_flush_screen(void)
{
	static int logged_once = 0;

	if (SCREEN.base == 0) {
		return;
	}
	clean_dcache(SCREEN.base, SCREEN.base + (uint64_t)SCREEN.stride * SCREEN.height);
	if (GOP != NULL && GOP->blt != NULL) {
		/*
		 * Xiaomi 15 (dada) uses a DSI command-mode OLED panel. Writing directly to
		 * GOP->mode->fb_base + clean_dcache updates DRAM, while calling UEFI DisplayDxe
		 * GOP->blt triggers the actual panel frame transfer (TE/CMD flush).
		 * Try EfiBltVideoToVideo (op=3, no pixel-format conversion), and also issue a
		 * 1x1 corner EfiBltVideoFill (op=0) with DADA_MENU_BG so DisplayDxe never
		 * short-circuits a src==dst blit.
		 */
		uint32_t bg_px = DADA_MENU_BG;
		efi_status st3 = GOP->blt(GOP, NULL, 3u, 0, 0, 0, 0,
		    (uint64_t)SCREEN.width, (uint64_t)SCREEN.height, 0);
		efi_status st0 = GOP->blt(GOP, &bg_px, 0u, 0, 0, 0, 0, 1, 1, 0);
		if (!logged_once) {
			logged_once = 1;
			print("menu: gop blt op3=%x op0=%x fmt=%d\n",
			    (uint64_t)st3, (uint64_t)st0,
			    (uint64_t)(GOP->mode && GOP->mode->info ? GOP->mode->info->pixel_format : 99u));
		}
	}
}

static int
dada_s_append(char *dst, int cap, int n, const char *s)
{
	while (*s && n < cap - 1) {
		dst[n++] = *s++;
	}
	dst[n] = 0;
	return n;
}

static int
dada_s_dec(char *dst, int cap, int n, uint64_t v)
{
	char tmp[20];
	int k = 0;

	do {
		tmp[k++] = (char)('0' + (int)(v % 10));
		v /= 10;
	} while (v);
	while (k > 0 && n < cap - 1) {
		dst[n++] = tmp[--k];
	}
	dst[n] = 0;
	return n;
}

struct dada_menu_state {
	int have_ram, have_ufs;
	char part[40];
	uint32_t ufs_size;
	uint64_t ram_size;
	int choice;
	int total_secs;
	int countdown;
	int pct;
	int paused;
};

static int
dada_menu_text_h(int scale)
{
	int num = (scale <= 1) ? 4 : (scale == 2 ? 5 : (scale == 3 ? 7 : scale * 2));
	return (UI_GLYPH_H * num) / 4;
}

static void
dada_menu_draw_footer(const struct dada_menu_state *st)
{
	int W = (int)SCREEN.width, H = (int)SCREEN.height;
	int margin = W * 6 / 100, hint_y, cd_y, bar_y, bar_h, bar_w, clear_y, hw, cw, fill_w;
	char cd[48];
	int n = 0;

	if (SCREEN.base == 0) {
		return;
	}
	if (margin < 16) {
		margin = 16;
	}
	hint_y = H - H * 15 / 100;
	cd_y = H - H * 11 / 100;
	bar_y = H - H * 8 / 100;
	bar_h = H / 180;
	if (bar_h < 10) {
		bar_h = 10;
	}
	bar_w = W - 2 * margin;
	clear_y = hint_y - 30;
	if (clear_y < 0) {
		clear_y = 0;
	}
	ui_fill(0, clear_y, W, H - clear_y, DADA_MENU_BG);

	const char *hint = "Vol+/Vol- Select  |  Power Confirm";
	hw = ui_measure_text_ex(hint, 48, 2, 0);
	ui_draw_text_ex((W - hw) / 2, hint_y, hint, 2, 48, UI_TEXT_SEC, DADA_MENU_BG, 0, 0);

	if (st->paused) {
		n = dada_s_append(cd, (int)sizeof(cd), n, "Countdown paused");
	} else {
		n = dada_s_append(cd, (int)sizeof(cd), n, "Countdown: ");
		n = dada_s_dec(cd, (int)sizeof(cd), n, (uint64_t)st->countdown);
		n = dada_s_append(cd, (int)sizeof(cd), n, "s");
	}
	cw = ui_measure_text_ex(cd, 48, 2, 0);
	ui_draw_text_ex((W - cw) / 2, cd_y, cd, 2, 48, st->paused ? UI_AMBER : UI_TEXT_PRI, DADA_MENU_BG, 0, 1);

	ui_round_rect(margin, bar_y, bar_w, bar_h, bar_h / 2, 0, UI_TRACK_BG, UI_TRACK_BG, DADA_MENU_BG);
	fill_w = bar_w * st->pct / 100;
	if (fill_w > 0) {
		if (fill_w < bar_h) {
			fill_w = bar_h;
		}
		ui_round_rect(margin, bar_y, fill_w, bar_h, bar_h / 2, 0,
		    st->paused ? UI_AMBER : UI_WHITE, UI_WHITE, UI_TRACK_BG);
	}
	dada_menu_flush_screen();
}

static void
dada_menu_status_line(const struct dada_menu_state *st, char *out, int cap)
{
	int n = 0;

	if (st->have_ufs && !st->have_ram) {
		n = dada_s_append(out, cap, n, "Payload: ");
		n = dada_s_append(out, cap, n, st->part);
		n = dada_s_append(out, cap, n, "@4MB (");
		n = dada_s_dec(out, cap, n, ((uint64_t)st->ufs_size + 1048575) / 1048576);
		n = dada_s_append(out, cap, n, " MB)");
		if (dada_loader_slot != 0) {
			n = dada_s_append(out, cap, n, dada_loader_slot == 'a' ? " [Slot A]" : " [Slot B]");
		}
	} else if (st->have_ram) {
		n = dada_s_append(out, cap, n, "Payload: RAM (");
		n = dada_s_dec(out, cap, n, (st->ram_size + 1048575) / 1048576);
		n = dada_s_append(out, cap, n, " MB)");
	} else {
		n = dada_s_append(out, cap, n, "No UFS payload -> USB Fastboot");
	}
	out[n] = 0;
}

static void
dada_menu_draw_full(const struct dada_menu_state *st)
{
	int W = (int)SCREEN.width, H = (int)SCREEN.height;
	int margin, card_w, title_scale, title_y, sub_scale, sub_y, card_h, gap, y, opt_scale;
	const char *title = "XIAOMI 15  iOS 26";
	char opt_android[48];
	const char *opts[3];
	char status[96];
	int an = 0;

	opts[0] = "[1] Boot iOS 26";
	opts[2] = "[3] USB Fastboot Debug";
	an = dada_s_append(opt_android, (int)sizeof(opt_android), an, "[2] Reboot to Android");
	if (dada_android_slot != 0) {
		an = dada_s_append(opt_android, (int)sizeof(opt_android), an, " (Slot ");
		if (an < (int)sizeof(opt_android) - 1) {
			opt_android[an++] = dada_android_slot == 'a' ? 'A' : 'B';
			opt_android[an] = 0;
		}
		an = dada_s_append(opt_android, (int)sizeof(opt_android), an, ")");
	}
	opts[1] = opt_android;

	if (SCREEN.base == 0) {
		return;
	}
	dada_display_wake(0);
	ui_fill(0, 0, W, H, DADA_MENU_BG);
	margin = W * 6 / 100;
	if (margin < 16) {
		margin = 16;
	}
	card_w = W - 2 * margin;

	title_scale = W >= 1000 ? 4 : (W >= 700 ? 3 : 2);
	title_y = H * 8 / 100;
	int tw = ui_measure_text_ex(title, 32, title_scale, 0);
	ui_draw_text_ex((W - tw) / 2, title_y, title, title_scale, 32, UI_WHITE, DADA_MENU_BG, 0, 1);

	dada_menu_status_line(st, status, (int)sizeof(status));
	sub_scale = 2;
	if (ui_measure_text_ex(status, 90, sub_scale, 0) > W - 2 * margin) {
		sub_scale = 1;
	}
	sub_y = H * 11 / 100 + 10;
	int sw = ui_measure_text_ex(status, 90, sub_scale, 0);
	uint32_t scol = (st->have_ram || st->have_ufs) ? UI_TEXT_SEC : UI_AMBER;
	ui_draw_text_ex((W - sw) / 2, sub_y, status, sub_scale, 90, scol, DADA_MENU_BG, 0, 0);

	card_h = H * 6 / 100;
	if (card_h < 96) {
		card_h = 96;
	}
	gap = H * 11 / 1000;
	if (gap < 12) {
		gap = 12;
	}
	y = H * 30 / 100;
	opt_scale = W >= 1000 ? 3 : 2;
	for (int i = 0; i < 3; i++) {
		int sel = (i == st->choice);
		uint32_t fill = sel ? UI_CARD_SEL_BG : UI_CARD_BG;
		uint32_t border = sel ? UI_CARD_SEL_BORDER : UI_CARD_BORDER;
		uint32_t fg = sel ? UI_TEXT_SEL_PRI : UI_TEXT_PRI;
		int ow = ui_measure_text_ex(opts[i], 40, opt_scale, 0);
		int oh = dada_menu_text_h(opt_scale);
		int tx = (W - ow) / 2;
		int ty = y + (card_h - oh) / 2;

		if (tx < margin + 20) {
			tx = margin + 20;
		}
		ui_round_rect(margin, y, card_w, card_h, card_h / 4, 2, fill, border, DADA_MENU_BG);
		ui_draw_text_ex(tx, ty, opts[i], opt_scale, 40, fg, fill, 0, sel ? 1 : 0);
		y += card_h + gap;
	}
	dada_menu_draw_footer(st);
}

static void
dada_menu_loading(const char *part, uint32_t size)
{
	int W = (int)SCREEN.width, H = (int)SCREEN.height;
	const char *line = "Loading iOS 26 from UFS...";
	char sub[64];
	int scale = 3, n = 0, w, sw, oh;

	if (SCREEN.base == 0) {
		return;
	}
	dada_display_wake(0);
	ui_fill(0, 0, W, H, DADA_MENU_BG);
	w = ui_measure_text_ex(line, 48, scale, 0);
	if (w > W - 80) {
		scale = 2;
		w = ui_measure_text_ex(line, 48, scale, 0);
	}
	oh = dada_menu_text_h(scale);
	ui_draw_text_ex((W - w) / 2, H / 2 - oh / 2, line, scale, 48, UI_WHITE, DADA_MENU_BG, 0, 1);

	n = dada_s_append(sub, (int)sizeof(sub), n, part);
	n = dada_s_append(sub, (int)sizeof(sub), n, "@4MB (");
	n = dada_s_dec(sub, (int)sizeof(sub), n, ((uint64_t)size + 1048575) / 1048576);
	n = dada_s_append(sub, (int)sizeof(sub), n, " MB)");
	sw = ui_measure_text_ex(sub, 48, 2, 0);
	ui_draw_text_ex((W - sw) / 2, H / 2 + oh, sub, 2, 48, UI_TEXT_SEC, DADA_MENU_BG, 0, 0);
	dada_menu_flush_screen();
}

static void
dada_menu_error(const char *msg, const char *sub)
{
	int W = (int)SCREEN.width, H = (int)SCREEN.height;
	int scale = 3, w, sw, oh;

	if (SCREEN.base == 0) {
		return;
	}
	dada_display_wake(0);
	ui_fill(0, 0, W, H, DADA_MENU_BG);
	w = ui_measure_text_ex(msg, 48, scale, 0);
	if (w > W - 80) {
		scale = 2;
		w = ui_measure_text_ex(msg, 48, scale, 0);
	}
	oh = dada_menu_text_h(scale);
	ui_draw_text_ex((W - w) / 2, H / 2 - oh, msg, scale, 48, UI_RED, DADA_MENU_BG, 0, 1);
	sw = ui_measure_text_ex(sub, 48, 2, 0);
	ui_draw_text_ex((W - sw) / 2, H / 2 + oh, sub, 2, 48, UI_TEXT_SEC, DADA_MENU_BG, 0, 0);
	dada_menu_flush_screen();
}

static void
dada_menu_fastboot(void)
{
	int W = (int)SCREEN.width, H = (int)SCREEN.height;
	const char *line = "USB Fastboot Debug Mode (xnuloader)";
	const char *sub = "Waiting for host commands over USB...";
	int scale = 3, w, sw, oh;

	if (SCREEN.base == 0) {
		return;
	}
	dada_display_wake(0);
	ui_fill(0, 0, W, H, DADA_MENU_BG);
	w = ui_measure_text_ex(line, 48, scale, 0);
	if (w > W - 80) {
		scale = 2;
		w = ui_measure_text_ex(line, 48, scale, 0);
	}
	oh = dada_menu_text_h(scale);
	ui_draw_text_ex((W - w) / 2, H / 2 - oh / 2, line, scale, 48, UI_WHITE, DADA_MENU_BG, 0, 1);
	sw = ui_measure_text_ex(sub, 48, 2, 0);
	ui_draw_text_ex((W - sw) / 2, H / 2 + oh, sub, 2, 48, UI_TEXT_SEC, DADA_MENU_BG, 0, 0);
	dada_menu_flush_screen();
}

/* ------------------------------------------------------------------------ */
/* Menu input: UEFI con_in + SPMI observer, non-blocking USB takeover       */

static void
dada_menu_drain_keys(efi_simple_text_input *cin)
{
	efi_input_key key;

	if (cin == NULL) {
		return;
	}
	for (int guard = 0; guard < 1024; guard++) {
		if (EFI_ERROR(cin->read_key_stroke(cin, &key))) {
			break;
		}
	}
}

/* Wait for buttons held from boot to be released (SPMI live logic). */
static void
dada_menu_wait_spmi_release(struct dada_spmi_ctx *spmi, efi_simple_text_input *cin, uint64_t freq)
{
	int held = (spmi->pwr.usable && !spmi->pwr.live) || (spmi->vol_down.usable && !spmi->vol_down.live) ||
	    (spmi->vol_up.usable && !spmi->vol_up.live);
	uint64_t t0;

	if (!held) {
		return;
	}
	t0 = READ_SYSREG(CNTVCT_EL0);
	while (READ_SYSREG(CNTVCT_EL0) - t0 < freq * 5) {
		uint8_t rt = 0;

		if ((spmi->pwr.usable || spmi->vol_down.usable) &&
		    dada_spmi_obsrv_read(spmi->pon_ch, 0x10, &rt, 1)) {
			dada_spmi_btn_edge(&spmi->pwr, (rt & 0x80u) != 0);
			dada_spmi_btn_edge(&spmi->vol_down, (rt & 0x40u) != 0);
		}
		if (spmi->vol_up.usable && dada_spmi_obsrv_read(spmi->pin_ch, 0x10, &rt, 1)) {
			dada_spmi_btn_edge(&spmi->vol_up, (rt & 0x01u) == 0);
		}
		dada_menu_drain_keys(cin);
		held = (spmi->pwr.usable && !spmi->pwr.live) || (spmi->vol_down.usable && !spmi->vol_down.live) ||
		    (spmi->vol_up.usable && !spmi->vol_up.live);
		if (!held) {
			break;
		}
		BS->stall(10000);
	}
}

/*
 * One non-blocking USB poll while the menu is up. getvar: is answered in place;
 * any other command means the host takes over: run it and leave the menu.
 */
static int
dada_menu_usb_poll(void)
{
	uint32_t msg = UsbDeviceEventNoEvent;
	uint64_t size = 0, n;
	usb_device_event_data data;
	char cmd[128];

	if (!usb_up || USB == NULL) {
		return 0;
	}
	if (!usb_rx_queued && usb_connected && !EFI_ERROR(USB->send(USB_EP_OUT, 511, usb_rx_buf))) {
		usb_rx_queued = 1;
	}
	USB->handle_event(&msg, &size, &data);
	if (msg == UsbDeviceEventDeviceStateChange) {
		usb_connected = (data.device_state == UsbDeviceStateConnected);
		usb_rx_queued = 0;
		return 0;
	}
	if (msg != UsbDeviceEventTransferNotification || data.transfer.endpoint_index != USB_EP_OUT) {
		return 0;
	}
	usb_rx_queued = 0;
	if (data.transfer.status != UsbDeviceTransferStatusCompleteOK || data.transfer.bytes_completed == 0) {
		return 0;
	}
	n = data.transfer.bytes_completed < sizeof(cmd) - 1 ? data.transfer.bytes_completed : sizeof(cmd) - 1;
	memcpy(cmd, usb_rx_buf, (size_t)n);
	cmd[n] = 0;
	if (starts_with(cmd, "getvar:") || starts_with(cmd, "oem screenshot") || starts_with(cmd, "upload")) {
		fb_command(cmd);
		return 0;
	}
	/* download:, oem run, oem read, oem recovery, ...: host takes over */
	boot_menu_active = 0;
	fb_command(cmd);
	return 1;
}

static int dada_menu_start_paused;

static int
dada_boot_menu(int have_ram, int have_ufs, const char *ufs_part, uint32_t ufs_size, uint64_t ram_size)
{
	struct dada_menu_state st;
	efi_simple_text_input *cin = (efi_simple_text_input *)ST->con_in;
	struct dada_spmi_ctx spmi;
	uint64_t freq, poll_ticks, start, last_spmi, last_pet;
	int any;

	memset(&st, 0, sizeof(st));
	st.have_ram = have_ram;
	st.have_ufs = have_ufs;
	st.ufs_size = ufs_size;
	st.ram_size = ram_size;
	if (ufs_part != NULL) {
		int k = 0;
		while (k < 39 && ufs_part[k] != 0) {
			st.part[k] = ufs_part[k];
			k++;
		}
		st.part[k] = 0;
	}
	any = have_ram || have_ufs;
	st.choice = any ? 0 : 2;        /* no payload: default to USB Fastboot */
	st.total_secs = any ? 8 : 3;
	st.countdown = st.total_secs;
	st.pct = 100;
	st.paused = dada_menu_start_paused;
	dada_menu_start_paused = 0;

	print("menu: enter ram=%d ufs=%d fb=%x %dx%d blt=%d\n",
	    (uint64_t)have_ram, (uint64_t)have_ufs, SCREEN.base,
	    (uint64_t)SCREEN.width, (uint64_t)SCREEN.height,
	    (uint64_t)(GOP != NULL && GOP->blt != NULL));

	dada_spmi_buttons_init(&spmi);
	freq = READ_SYSREG(CNTFRQ_EL0);
	if (freq == 0) {
		freq = 19200000;
	}
	poll_ticks = freq / 100;
	if (poll_ticks == 0) {
		poll_ticks = 1;
	}

	boot_menu_active = 1;
	/* clear held-key repeats from boot and wait for SPMI buttons to be released */
	dada_menu_drain_keys(cin);
	dada_menu_wait_spmi_release(&spmi, cin, freq);
	dada_menu_drain_keys(cin);

	dada_display_wake(0);
	dada_menu_draw_full(&st);
	{
		volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)SCREEN.base;
		unsigned st4 = SCREEN.stride / 4;
		uint32_t p_bg = fb[10 * st4 + 10];
		uint32_t p_card = fb[850 * st4 + 600];
		uint64_t non_bg = 0;
		for (uint32_t y = 0; y < SCREEN.height; y += 4) {
			for (uint32_t x = 0; x < SCREEN.width; x += 4) {
				if (fb[y * st4 + x] != DADA_MENU_BG) {
					non_bg++;
				}
			}
		}
		print("menu: fb_chk bg=%x card=%x non_bg_16th=%d\n",
		    (uint64_t)p_bg, (uint64_t)p_card, non_bg);
	}

	start = READ_SYSREG(CNTVCT_EL0);
	last_spmi = start;
	last_pet = start;
	uint64_t last_key_ticks = 0;
	uint64_t key_debounce = freq / 5;   /* 200 ms shared debounce across con_in and SPMI */
	uint64_t confirm_guard = (freq * 4) / 5; /* 800 ms post-draw guard against boot power-key bounce */
	for (;;) {
		int dirty_full = 0, confirm = 0;
		uint64_t now;

		for (int u = 0; u < 16; u++) {
			if (dada_menu_usb_poll()) {
				boot_menu_active = 0;
				print("menu: exit choice=3 reason=usb elapsed_ms=%d\n",
				    (READ_SYSREG(CNTVCT_EL0) - start) * 1000 / freq);
				return DADA_MENU_FASTBOOT;
			}
		}
		now = READ_SYSREG(CNTVCT_EL0);
		if (cin != NULL) {
			efi_input_key key;

			for (int guard = 0; guard < 64 && !EFI_ERROR(cin->read_key_stroke(cin, &key)); guard++) {
				if (last_key_ticks != 0 && now - last_key_ticks < key_debounce) {
					continue;
				}
				if (key.scan_code == 0x0001) {
					st.choice = (st.choice + 2) % 3;
					dirty_full = 1;
					last_key_ticks = now;
				} else if (key.scan_code == 0x0002) {
					st.choice = (st.choice + 1) % 3;
					dirty_full = 1;
					last_key_ticks = now;
				} else if (key.unicode_char == '\r' || key.unicode_char == '\n' ||
				    key.unicode_char == ' ') {
					if (now - start < confirm_guard) {
						continue;
					}
					confirm = 1;
					last_key_ticks = now;
					break;
				}
				if (dirty_full && !st.paused) {
					st.paused = 1;
				}
			}
		}
		if (confirm) {
			boot_menu_active = 0;
			print("menu: exit choice=%d reason=cin elapsed_ms=%d\n",
			    (uint64_t)(st.choice + 1), (now - start) * 1000 / freq);
			return st.choice + 1;
		}

		now = READ_SYSREG(CNTVCT_EL0);
		if (now - last_spmi >= poll_ticks) {
			uint8_t rt = 0;
			int up_edge = 0, down_edge = 0, pwr_edge = 0;

			last_spmi = now;
			if ((spmi.pwr.usable || spmi.vol_down.usable) &&
			    dada_spmi_obsrv_read(spmi.pon_ch, 0x10, &rt, 1)) {
				pwr_edge = dada_spmi_btn_edge(&spmi.pwr, (rt & 0x80u) != 0);
				down_edge = dada_spmi_btn_edge(&spmi.vol_down, (rt & 0x40u) != 0);
			}
			if (spmi.vol_up.usable && dada_spmi_obsrv_read(spmi.pin_ch, 0x10, &rt, 1)) {
				up_edge = dada_spmi_btn_edge(&spmi.vol_up, (rt & 0x01u) == 0);
			}
			if ((up_edge || down_edge || pwr_edge) &&
			    (last_key_ticks == 0 || now - last_key_ticks >= key_debounce)) {
				if (up_edge) {
					last_key_ticks = now;
					st.choice = (st.choice + 2) % 3;
					dirty_full = 1;
				} else if (down_edge) {
					last_key_ticks = now;
					st.choice = (st.choice + 1) % 3;
					dirty_full = 1;
				} else if (pwr_edge) {
					if (now - start >= confirm_guard) {
						boot_menu_active = 0;
						print("menu: exit choice=%d reason=pwr elapsed_ms=%d\n",
						    (uint64_t)(st.choice + 1), (now - start) * 1000 / freq);
						return st.choice + 1;
					}
				}
				if (dirty_full && !st.paused) {
					st.paused = 1;
				}
			}
		}
		if (st.paused) {
			if (dirty_full) {
				dada_menu_draw_full(&st);
			}
		} else {
			uint64_t elapsed = now - start;
			uint64_t total_ticks = (uint64_t)st.total_secs * freq;

			if (elapsed >= total_ticks) {
				boot_menu_active = 0;
				print("menu: exit choice=%d reason=timeout elapsed_ms=%d\n",
				    (uint64_t)(st.choice + 1), elapsed * 1000 / freq);
				return st.choice + 1;
			}
			int sec_left = st.total_secs - (int)(elapsed / freq);
			int pct_left = (int)((total_ticks - elapsed) * 100 / total_ticks);

			if (pct_left < 0) {
				pct_left = 0;
			}
			if (dirty_full) {
				st.countdown = sec_left;
				st.pct = pct_left;
				dada_menu_draw_full(&st);
			} else if (sec_left != st.countdown) {
				st.countdown = sec_left;
				st.pct = pct_left;
				dada_menu_draw_footer(&st);
			}
		}
		if (now - last_pet >= freq) {
			last_pet = now;
			wdt_pet();
		}
		BS->stall(10000);
	}
}

static void
dada_oem_menu_show(void)
{
	char ufs_part[40];
	uint32_t ufs_size = 0;
	int have_ufs;

	ufs_part[0] = 0;
	have_ufs = dada_probe_ufs_payload(ufs_part, &ufs_size);
	dada_menu_start_paused = 1;
	int choice = dada_boot_menu(0, have_ufs, ufs_part, ufs_size, 0);
	boot_menu_active = 0;
	if (choice == DADA_MENU_REBOOT_ANDROID) {
		if (dada_android_slot != 0) {
			const char *err = dada_slot_switch_to_android();
			if (err != NULL) {
				dada_menu_error(err, "Returning to USB Fastboot...");
				return;
			}
		}
		reboot();
	} else if (choice == DADA_MENU_BOOT_IOS && have_ufs) {
		dada_menu_loading(ufs_part, ufs_size);
		if (dada_load_ufs_payload(ufs_part, ufs_size)) {
			dada_slot_maintain_current();
			run_kernel(0, 0);
		}
	}
	dada_menu_fastboot();
}
