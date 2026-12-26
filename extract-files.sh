#!/bin/bash
#
# Copyright (C) 2018-2019 The LineageOS Project
#
# SPDX-License-Identifier: Apache-2.0
#

set -e

# Load extract_utils and do some sanity checks
MY_DIR="${BASH_SOURCE%/*}"
if [[ ! -d "${MY_DIR}" ]]; then MY_DIR="${PWD}"; fi

LINEAGE_ROOT="${MY_DIR}"/../../..

HELPER="${LINEAGE_ROOT}/vendor/lineage/build/tools/extract_utils.sh"
# RR-Q keeps the helper in vendor/rr
[ -f "${HELPER}" ] || HELPER="${LINEAGE_ROOT}/vendor/rr/build/tools/extract_utils.sh"
if [ ! -f "${HELPER}" ]; then
    echo "Unable to find helper script at ${HELPER}"
    exit 1
fi
source "${HELPER}"

# Default to sanitizing the vendor folder before extraction
CLEAN_VENDOR=true

ONLY_COMMON=
KANG=
SECTION=

while [ "${#}" -gt 0 ]; do
    case "${1}" in
        -o | --only-common )
                ONLY_COMMON=false
                ;;
        -n | --no-cleanup )
                CLEAN_VENDOR=false
                ;;
        -k | --kang )
                KANG="--kang"
                ;;
        -s | --section )
                SECTION="${2}"; shift
                CLEAN_VENDOR=false
                ;;
        * )
                SRC="${1}"
                ;;
    esac
    shift
done

if [ -z "${SRC}" ]; then
    SRC="adb"
fi

# Bytes of the file at an offset, as lowercase hex
function hex_at() {
    od -An -tx1 -v -j "$(( $2 ))" -N "$(( ${#3} / 2 ))" "$1" | tr -d ' \n'
}

# Raise the flashlight from Sony's 15 mA to 75 mA per LED (150 mA for both):
# CameraFlashLed::turnOnTorch loads a fixed 15 for the default torch level and
# writes it to both LEDs. Load 75 instead. Patches nothing unless the bytes match.
function torch_150ma() {
    local file="$1"
    if [ "$(hex_at "$file" 0x103aa0 e80f0032)" != "e80f0032" ]; then
        echo "${file##*/}: not the expected libcammw, flashlight left at 15 mA" >&2
        return 0
    fi
    printf '\x68\x09\x80\x52' | dd of="$file" bs=1 seek="$(( 0x103aa0 ))" conv=notrunc status=none
}

PATCHELF="${PATCHELF:-${MY_DIR}/tools/patchelf-0_9}"

function blob_fixup() {
    case "${1}" in
    system/lib64/libwfdnative.so | vendor/lib64/libvpplibrary.so | vendor/lib64/libswiqisettinghelper.so | /vendor/lib64/vendor.somc.hardware.swiqi@1.0-impl.so)
        sed -i "s/android.hidl.base@1.0.so/libhidlbase.so\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00/" "${2}"
        ;;
    vendor/lib64/libcammw.so)
        torch_150ma "${2}"
        ;;
    vendor/bin/hw/android.hardware.biometrics.fingerprint@2.1-service-rbs)
        # Read a finger that is already on the power key (hardware/egis-shim)
        grep -q libegis_held_finger_shim.so "${2}" ||
            "${PATCHELF}" --add-needed libegis_held_finger_shim.so "${2}"
        ;;
    esac
}

# Initialize the helper for common device
setup_vendor "${DEVICE_COMMON}" "${VENDOR}" "${LINEAGE_ROOT}" true "${CLEAN_VENDOR}"

extract "${MY_DIR}/proprietary-files.txt" "${SRC}" "${KANG}" --section "${SECTION}"

if [ -z "${ONLY_COMMON}" ] && [ -s "${MY_DIR}/../${DEVICE}/proprietary-files.txt" ]; then
    # Reinitialize the helper for device
    source "${MY_DIR}/../${DEVICE}/extract-files.sh"
    setup_vendor "${DEVICE}" "${VENDOR}" "${LINEAGE_ROOT}" false "${CLEAN_VENDOR}"

    extract "${MY_DIR}/../${DEVICE}/proprietary-files.txt" "${SRC}" "${KANG}" --section "${SECTION}"
fi

"${MY_DIR}/setup-makefiles.sh"
