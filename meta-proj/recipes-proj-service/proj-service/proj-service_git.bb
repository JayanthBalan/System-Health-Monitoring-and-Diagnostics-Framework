
SUMMARY = "System Health Monitoring and Diagnostics Framework"
DESCRIPTION = "SHMDF Daemon"

LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "git://github.com/JayanthBalan/System-Health-Monitoring-and-Diagnostics-Framework.git;protocol=https;branch=main \ 
file://shmdf-start-stop"

PV = "1.0+git${SRCPV}"
SRCREV = "c0c5bbe2ba1067d7dd1cf6e4a481de5b115e7200"

S = "${WORKDIR}/git/source-code"

inherit module update-rc.d

do_install:append() {
    install -d ${D}${bindir}
    install -m 0755 ${B}/shmdf-poll ${D}${bindir}/shmdf-poll
    install -m 0755 ${S}/shmdf_unload ${D}${bindir}/shmdf_unload
    install -m 0755 ${S}/shmdf_load ${D}${bindir}/shmdf_load

    install -d ${D}${sysconfdir}/init.d
    install -m 0755 ${WORKDIR}/shmdf-start-stop ${D}${sysconfdir}/init.d/shmdf-start-stop
}

FILES:${PN} += "${sysconfdir}/init.d/shmdf-start-stop ${bindir}/shmdf-poll"

INITSCRIPT_PACKAGES = "${PN}"
INITSCRIPT_NAME:${PN} = "shmdf-start-stop"
INITSCRIPT_PARAMS:${PN} = "defaults 95"

