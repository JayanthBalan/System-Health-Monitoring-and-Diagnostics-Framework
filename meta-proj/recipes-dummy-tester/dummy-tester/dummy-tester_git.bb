
SUMMARY = "System Health Monitoring and Diagnostics Framework"
DESCRIPTION = "Dummy Tester"

LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "git://github.com/JayanthBalan/System-Health-Monitoring-and-Diagnostics-Framework.git;protocol=https;branch=main"

PV = "1.0+git${SRCPV}"
SRCREV = "f94388122f89ca385205437aa49e6f4211d4c3ab"

S = "${WORKDIR}/git/tester"

do_install:append() {
    install -d ${D}${bindir}
    install -m 0755 ${B}/dummy-proc ${D}${bindir}/dummy-proc
}

FILES:${PN} += "${bindir}/dummy-proc"
