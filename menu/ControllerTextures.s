/* SPDX-License-Identifier: GPL-2.0-or-later */

	.section .rodata

	.macro controller_texture symbol, texture
	.balign 32
	.globl \symbol
\symbol:
	.incbin "\texture"
	.endm

	controller_texture ControlEmptyTexture, menu/resources/cntrlEmpty.tx
	controller_texture ControlGameCubeTexture, menu/resources/cntrlGC.tx
	controller_texture ControlWiimoteTexture, menu/resources/cntrlWM.tx
	controller_texture ControlWiimoteNunchukTexture, menu/resources/cntrlWNC.tx
	controller_texture ControlClassicTexture, menu/resources/cntrlClassic.tx
	controller_texture ControlWiiUProTexture, menu/resources/cntrlWUPro.tx
	controller_texture ControlN64PhotoTexture, menu/resources/cntrlN64Photo.tx
