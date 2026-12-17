// Restarts the phone with a reboot reason the bootloader acts on, as
// `adb reboot bootloader` does: reboot-to bootloader. Busybox's reboot
// cannot pass one. The kernel hands the string to the reboot-mode driver.
//
//   reboot-to [bootloader|recovery|...]
#include <linux/reboot.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(int argc, char **argv) {
	const char *why = argc > 1 ? argv[1] : "bootloader";
	sync();
	syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
		LINUX_REBOOT_CMD_RESTART2, why);
	perror("reboot");
	return 1;
}
