
SUMMARY = "System Health Monitoring and Diagnostics Framework"
DESCRIPTION = "Dummy Tester"

LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "git://github.com/JayanthBalan/System-Health-Monitoring-and-Diagnostics-Framework.git;protocol=https;branch=test-ver2"

PV = "1.0+git${SRCPV}"
SRCREV = "5e60673c801c43e6d910b2785fc4040a236c324f"

S = "${WORKDIR}/git/tester"

do_install:append() {
    install -d ${D}${bindir}
    install -m 0755 ${B}/dummy-proc ${D}${bindir}/dummy-proc
}

FILES:${PN} += "${bindir}/dummy-proc"
