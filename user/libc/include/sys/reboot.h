#pragma once

#define RB_POWER_OFF 0x4321fedc
#define RB_AUTOBOOT 0x01234567

// any command powers off this kernel
int reboot(int cmd);
