SUMMARY = "Zybo RasterIX DMA transport"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://zybo_rix_dma.c;beginline=1;endline=1;md5=fcab174c20ea2e2bc0be64b493708266"
inherit module
SRC_URI = "file://Makefile file://zybo_rix_dma.c file://zybo_rix_dma.h"
S = "${WORKDIR}"
RPROVIDES:${PN} += "kernel-module-zybo-rix-dma"
