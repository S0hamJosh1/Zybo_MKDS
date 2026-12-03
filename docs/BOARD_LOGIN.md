# Current Zybo board login

These credentials apply to the SD card configured during UART diagnosis on
2026-12-02. They are recorded here at the board owner's request in this private
repository; they are not the default credentials for a fresh PetaLinux image.

- Username: `petalinux`
- Password: `lONqS0OpxvNokqG/4nFQDR4WgO8ipFFXaA1!`

Connect the UART console at 115200 baud, 8 data bits, no parity, 1 stop bit,
with flow control disabled. Password entry does not display characters.
Use the same password for `sudo`; for a root shell, run `sudo -i` after logging in.
Direct root login is locked.

The password can be changed on the board using `passwd`. Update this handoff
if it changes. Everyone with repository access can read these credentials;
rotate the board password before making this repository public or sharing a copy.
