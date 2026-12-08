
SUMMARY = "System Health Monitoring and Diagnostics Framework"
DESCRIPTION = "Custom Process Register"

LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "git://github.com/JayanthBalan/System-Health-Monitoring-and-Diagnostics-Framework.git;protocol=https;branch=main" 
SRC_URI += "file://cdev-start-stop"

PV = "1.0+git${SRCPV}"
SRCREV = "f94388122f89ca385205437aa49e6f4211d4c3ab"

S = "${WORKDIR}/git/source-code2"

inherit module update-rc.d

INITSCRIPT_PACKAGES = "${PN}"
INITSCRIPT_NAME:${PN} = "cdev-start-stop"
INITSCRIPT_PARAMS:${PN} = "defaults 95 96"
FILES:${PN} += "${bindir}/proc-reg-load ${bindir}/proc-reg-unload"
FILES:${PN} += "${sysconfdir}/init.d/cdev-start-stop"

EXTRA_OEMAKE:append:task-install = " -C ${STAGING_KERNEL_DIR} M=${S}"
EXTRA_OEMAKE += "KERNELDIR=${STAGING_KERNEL_DIR}"

do_install:append() {
    install -d ${D}${sysconfdir}/init.d
    install -m 0755 ${WORKDIR}/cdev-start-stop ${D}${sysconfdir}/init.d/cdev-start-stop

    install -d ${D}${bindir}
	install -m 0755 ${S}/proc-reg-unload ${D}${bindir}/proc-reg-unload
    install -m 0755 ${S}/proc-reg-load ${D}${bindir}/proc-reg-load
}
