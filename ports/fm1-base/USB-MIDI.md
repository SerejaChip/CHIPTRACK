# USB MIDI controller v1 (CHIPTRACK 1.0)

Connect by a data USB cable and power on normally. The device is named CHIPTRACK.
No switch, SysEx request, remote firmware download or MIDI loopback is needed.
Local FM-1 playback continues; browser projects and device projects are separate.
Notes from external MIDI and sequencer playback are not echoed by this sender.

| Channel | Message | Values |
| --- | --- | --- |
| 1 | Note On / Off | Physical keyboard, 53 + key index + 12 * local octave; velocity 100 |
| 16 | CC 7 | MASTER, absolute 0..127 |
| 16 | CC 20..33 | OCT-, OCT+, FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC |
| 16 | CC 40..46 | SELECT, ALGORITHM, K1, K2, K3, K4, PRESETS |
| 16 | CC 80..106 | Physical keyboard positions, key index 0..26 |
| 16 | CC 118, value 49 | Protocol/profile marker before control events |
| 16 | CC 119, value 0 | Release browser panel state before resynchronization |

Buttons/physical keys use 127 down and 0 up. Encoders use relative two's
complement: 1..63 forwards, 127..65 backwards; larger turns split into packets.
Physical-key CCs drive the browser's normal keyboard path, including octave,
shortcuts, editing and recording. The browser suppresses channel 1's note copy
and the native transport/clock copy in this profile, preventing duplicate actions.
Generic DAWs should listen to channel 1 notes; channel 16 is panel control.

The native sender owns a fixed 512-packet queue in the audio task. It uses only
already-consumed input snapshots, not extra encoder reads. Up to 64 packets drain
per audio block when the platform has room. Under a prolonged stall, stale gestures
are discarded and replaced by all-notes-off, panel reset and the current held
state. USB connection generation changes also replace stale queued input. This
keeps memory bounded and releases recoverable held notes without growing a queue.
Short gestures during a disconnected/stalled connection cannot be reconstructed.

Testing (from source root; C compiler with standard C11):

    mkdir -p qa
    cc -std=c11 -Wall -Wextra -Werror tests/chip/test_controller_midi.c -o /tmp/ct-controller-test
    /tmp/ct-controller-test
    node verify-native-controller.mjs
    node verify-midi.mjs

The native test writes qa/controller-wire.json, consumed by the browser test.
The protocol marker remains 49 for compatibility with the r49 website. It is
a profile identifier, not the current release number. CHIPTRACK 1.0 adds no
changes to the USB MIDI controller protocol.
