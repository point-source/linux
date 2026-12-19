#!/bin/bash
# Toggle the DPAV / AV-endpoint test boot args on the 7.3.0-tbpcie+ entry only.
# Usage (as root):  bootargs-dpav.sh on    -> appledrm.enable_dpavctrl=1 appledrm.hdmi_audio=0
#                   bootargs-dpav.sh hdcp  -> "on" plus appledrm.enable_hdcp=1
#                   bootargs-dpav.sh av    -> "hdcp" plus appledrm.av_video_open=1 (also settable at runtime)
#                   bootargs-dpav.sh off   -> back to appledrm.hdmi_audio=1, no enable_dpavctrl
#                   bootargs-dpav.sh       -> show the current args
# Takes effect on the next boot. Other kernels' entries are not touched.
K=/boot/vmlinuz-7.3.0-tbpcie+
case "$1" in
on)  grubby --update-kernel=$K --args="appledrm.enable_dpavctrl=1 appledrm.hdmi_audio=0" ;;
hdcp) grubby --update-kernel=$K --args="appledrm.enable_dpavctrl=1 appledrm.hdmi_audio=0 appledrm.enable_hdcp=1" ;;
av)   grubby --update-kernel=$K --args="appledrm.enable_dpavctrl=1 appledrm.hdmi_audio=0 appledrm.enable_hdcp=1 appledrm.av_video_open=1" ;;
off) grubby --update-kernel=$K --remove-args="appledrm.enable_dpavctrl appledrm.enable_hdcp appledrm.av_video_open" --args="appledrm.hdmi_audio=1" ;;
esac
grubby --info=$K | grep -E "^(kernel|args)="
