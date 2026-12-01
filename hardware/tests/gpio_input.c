/******************************************************************************
* Copyright (C) 2023 Advanced Micro Devices, Inc. All Rights Reserved.
* SPDX-License-Identifier: MIT
******************************************************************************/
/* Zybo Z7-10 AXI GPIO input test. */
#include "platform.h"
#include "sleep.h"
#include "xil_io.h"
#include "xil_printf.h"
#include "xparameters.h"

int main(void)
{
    unsigned previous = 0x1000;
    init_platform();
    xil_printf("AXI GPIO input test - press BTN0 through BTN3\r\n");
    for (;;) {
        unsigned raw = Xil_In32(XPAR_AXI_GPIO_0_BASEADDR) & 0xfffU;
        if (raw != previous) {
            xil_printf("raw=0x%03x  buttons=0x%x\r\n", raw, raw >> 8);
            previous = raw;
        }
        usleep(20000);
    }
}