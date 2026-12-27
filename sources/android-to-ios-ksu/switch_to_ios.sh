#!/system/bin/sh
set -e

SVC="android.hardware.boot.IBootControl/default"

echo "========================================="
echo "  Xiaomi 15: Android (Slot A) -> iOS 26"
echo "========================================="

SUFFIX_B="$(service call "$SVC" 5 i32 1 2>&1)"
echo "[1/4] Check Slot 1 suffix: $SUFFIX_B"
case "$SUFFIX_B" in
  *"0062005f"*|*"_b"*) ;;
  *) echo "ERROR: Slot 1 is not _b! Aborting."; exit 1 ;;
esac

BOOTABLE_B="$(service call "$SVC" 6 i32 1 2>&1)"
echo "[2/4] Check Slot 1 bootable: $BOOTABLE_B"
case "$BOOTABLE_B" in
  *"00000000 00000001"*) ;;
  *) echo "ERROR: Slot 1 (_b) is not marked bootable! Aborting."; exit 1 ;;
esac

echo "[3/4] Calling official IBootControl setActiveBootSlot(1)..."
SET_RES="$(service call "$SVC" 9 i32 1 2>&1)"
echo "      $SET_RES"

ACTIVE="$(service call "$SVC" 1 2>&1)"
echo "[4/4] Verify active boot slot: $ACTIVE"
case "$ACTIVE" in
  *"00000000 00000001"*)
    echo "OK: Active boot slot is now Slot B (_b / iOS 26)!"
    echo "Rebooting in 2 seconds..."
    sync
    sleep 2
    svc power reboot || /system/bin/reboot
    ;;
  *)
    echo "ERROR: Active boot slot did not change to 1! Aborting reboot."
    exit 1
    ;;
esac
