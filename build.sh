#!/bin/bash

git submodule init
git submodule sync
git submodule update

source poky/oe-init-build-env "$PWD/build"

CONFLINE_bbb="MACHINE = \"beaglebone-yocto\""
CONFLINE_qemu="MACHINE = \"qemuarm64\""
if [[ $1 == "-bbb" || $2 == "-bbb" || $3 == "-bbb" || $4 == "-bbb" ]]; then
	CONFLINE=$CONFLINE_bbb
elif [[ $1 == "-qemu" || $2 == "-qemu" || $3 == "-qemu" || $4 == "-qemu" ]]; then
	CONFLINE=$CONFLINE_qemu
else
	CONFLINE=$CONFLINE_qemu
fi

if [[ -v CONFLINE ]]; then
	cat conf/local.conf | grep "${CONFLINE}" > /dev/null
	local_conf_info=$?
	
	if [ $local_conf_info -eq 0 ]; then
		echo "${CONFLINE} already exists in the local.conf file"	
	else
		sed -i "\|$CONFLINE_bbb|d" conf/local.conf
		sed -i "\|$CONFLINE_qemu|d" conf/local.conf

		echo "Append ${CONFLINE} in the local.conf file"
		echo ${CONFLINE} >> conf/local.conf
	fi
fi

mod_devdrive_layer() {
	bitbake-layers show-layers | grep "meta-devdrive" > /dev/null
	local layer_info=$?
	if [ $layer_info -ne 0 ];then
		echo "Adding meta-devdrive layer"
		bitbake-layers add-layer ../meta-devdrive
	else
		echo "meta-devdrive layer already exists"
	fi
}

mod_proj_layer() {
	bitbake-layers show-layers | grep "meta-proj" > /dev/null
	local layer_info=$?
	if [ $layer_info -ne 0 ];then
		echo "Adding meta-proj layer"
		bitbake-layers add-layer ../meta-proj
	else
		echo "meta-proj layer already exists"
	fi
}

if [[ $1 == "-proj" || $2 == "-proj" || $3 == "-proj" || $4 == "-proj" ]]; then
	mod_proj_layer
elif [[ $1 == "-devdrive" || $2 == "-devdrive" || $3 == "-devdrive" || $4 == "-devdrive" ]]; then
	mod_devdrive_layer
elif [[ $1 == "-clean" || $2 == "-clean" || $3 == "-clean" || $4 == "-clean" ]]; then
	bitbake-layers show-layers | grep "meta-proj" > /dev/null
	layer_info=$?
	if [ $layer_info -eq 0 ]; then
		bitbake-layers remove-layer meta-proj
	fi
	bitbake-layers show-layers | grep "meta-devdrive" > /dev/null
	layer_info=$?
	if [ $layer_info -eq 0 ]; then
		bitbake-layers remove-layer meta-devdrive
	fi
elif [[ $1 == "-cleandevdrive" || $2 == "-cleandevdrive" || $3 == "-cleandevdrive" || $4 == "-cleandevdrive" ]]; then
	bitbake-layers show-layers | grep "meta-devdrive" > /dev/null
	layer_info=$?
	if [ $layer_info -eq 0 ]; then
		bitbake-layers remove-layer meta-devdrive
	fi
elif [[ $1 == "-cleanproj" || $2 == "-cleanproj" || $3 == "-cleanproj" || $4 == "-cleanproj" ]]; then
	bitbake-layers show-layers | grep "meta-proj" > /dev/null
	layer_info=$?
	if [ $layer_info -eq 0 ]; then
		bitbake-layers remove-layer meta-proj
	fi
fi

set -e

if [[ $1 == "-minimal" || $2 == "-minimal" || $3 == "-minimal" || $4 == "-minimal" ]]; then
	bitbake core-image-minimal
else
	bitbake core-image-proj
fi
