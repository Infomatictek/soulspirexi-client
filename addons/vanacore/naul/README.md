# Naul appearance preview 1.2.1

Extract the archive into the VanaCore folder containing `addons`. For a previous preview, run `/naul off`, wait for your character to return and use `/addon reload naul`. For a fresh install, use `/addon load naul vanacore`.

* `/naul on` shows the Wyrm locally and enables True Zoom for the preview.
* `/naul up` and `/naul down` move the character by up to five percent of screen height from its visible position. Roaming and lock-on have separate adjustments.
* `/naul far` and `/naul near` change lock-on distance in steps of 0.15 times your usual distance.
* `/naul left`, `/naul right` and `/naul center` place Naul to either side or in the middle during lock-on. Roaming is unaffected.
* `/naul off` restores your character and camera. Wait for your character to return before unloading with `/addon unload naul`.

The preview starts 45% higher while roaming and 4% higher while locked on. Lock-on starts at 2.15 times your normal distance. Zoning or a server appearance update ends the preview. Only you see the change. Your actions, HP, enmity and hitbox are unchanged.

If the game closes unexpectedly during the preview, check Use True Zoom under Camera in `/vana`. The addon temporarily changes that setting. If an appearance sticks after an unload, zone or relog.

## Drachenward release requirement

Keep camera adjustment available to every player in Wyrm form. Preserve independent roaming and lock-on heights, lock-on distance and left, center and right positioning. A change to the Wyrm view must leave the normal character camera intact on return. The current preview keeps adjustments for the loaded session only.
