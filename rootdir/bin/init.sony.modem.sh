#!/vendor/bin/sh
# Modem profile helpers for XperiaParts, which may not read the modem firmware itself.
#   boot  on Japanese phones, use two SIMs if dual SIM was turned on (init.sony.rc, before the RIL)
#   save  store the choice in vendor.xperiaparts.dual_sim
#   ids   publish the profiles' config IDs, which differ between each region's firmware
# The choice is on persist because the modem keeps its profile through a data wipe or a new ROM:
# when Android's SIM count doesn't match the modem's, the phone process crashes over and over.

CHOICE=/mnt/vendor/persist/xperiaparts/dual_sim
CONFIGS=/vendor/firmware_mnt/image/modem_pr/mcfg/configs
japanese=false
[ "$(getprop vendor.radio.ltalabel.model)" = "JP" ] && japanese=true

case "$1" in
boot)
    if $japanese && [ "$(cat $CHOICE 2> /dev/null)" = "1" ]; then
        setprop vendor.radio.hardware.sku ds
    fi
    ;;
save)
    choice=$(getprop vendor.xperiaparts.dual_sim)
    echo "$choice" > $CHOICE && sync && [ "$(cat $CHOICE)" = "$choice" ] &&
            setprop vendor.xperiaparts.dual_sim.saved "$choice"
    ;;
ids)
    cd $CONFIGS || exit 1
    # The phone's own hardware profile (PDX206_K1: KDDI, single SIM) and the Japanese dual SIM
    # one for the same phone (PDX206_J2). Firmware that is dual SIM already has no use for this.
    single=$(tr -d '\r\n' < mcfg_hw/oem_hw.txt)
    dual="${single%_?1/mcfg_hw.mbn}_J2/mcfg_hw.mbn"
    if $japanese && [ "$single" != "${single%1/mcfg_hw.mbn}" ] && [ -f "$single" ] && [ -f "$dual" ]; then
        setprop ro.vendor.xperiaparts.modem.single_sim "$single"
        setprop ro.vendor.xperiaparts.modem.dual_sim "$dual"
    else
        single= dual=
    fi
    # "<sha1>=<path> ..."; only ro. properties may be this long
    setprop ro.vendor.xperiaparts.modem.profiles "$(find mcfg_sw -name '*.mbn' | sort |
            xargs sha1sum $single $dual | sed 's/  */=/' | tr '\n' ' ')"
    ;;
esac
