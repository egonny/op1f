/* Tiny Click's two routines at the unit's click (OS 1.7.3+0). It holds no instruction of the firmware.
 *
 * The unit's metronome makes its click in one of two routines of the firmware, one for each of the metronome's two
 * sounds, each called once an audio block on the audio thread by one caller, and each adding the click into the
 * sound's two buffers. The pack's table (tinyclick_table.s, made from profile.json) has the loader put a JUMP.a to
 * tinyclick_click_a or tinyclick_click_b over the first eight bytes of the routine, and copy the instructions those
 * bytes held (a few whole ones, none relative to its own place) into a room of this pack's zeroed data with a JUMP.a
 * back behind them: a CALL of the room is the firmware's routine as it always was, returning to the one who called it.
 *
 * What a routine of ours does, as the meter's hook (the looper's) does it. The two differ in their room only:
 *   1. The caller's return address (RETS) and the room are kept in two words of the pack's own zeroed data, so that SP and
 *      every word at and above it are the caller's at the call. Each routine of the firmware has one caller, both on the
 *      audio thread, and neither is entered before the other has returned, so one pair is enough. R3 and P1 may change:
 *      a call may change them and they carry no argument.
 *   2. tinyclick_click_before() runs with every register pushed around it, and the twelve bytes of argument space every
 *      call must have (tools/stub_calls.py).
 *   3. CALL the room: the firmware's routine, once, with the registers and the stack the caller gave it.
 *   4. tinyclick_click_after() runs with every register the routine left pushed around it.
 *   5. RETS is taken back from its word, the registers popped, and RTS goes back to the caller as the routine would.
 */
.text
.align 2

.global tinyclick_click_a
.type tinyclick_click_a, STT_FUNC
tinyclick_click_a:
    P1.H = click_room_a;
    P1.L = click_room_a;
    JUMP.S click_common;
.size tinyclick_click_a, .-tinyclick_click_a

.global tinyclick_click_b
.type tinyclick_click_b, STT_FUNC
tinyclick_click_b:
    P1.H = click_room_b;
    P1.L = click_room_b;
click_common:
    [--SP] = (R7:0, P5:0);
    P0.H = click_kept;
    P0.L = click_kept;
    R3 = RETS;
    [P0] = R3;
    [P0 + 4] = P1;
    SP += -12;
    CALL tinyclick_click_before;
    SP += 12;
    (R7:0, P5:0) = [SP++];
    P1.H = click_kept;
    P1.L = click_kept;
    P1 = [P1 + 4];
    CALL (P1);
    [--SP] = ASTAT;
    [--SP] = (R7:0, P5:0);
    SP += -12;
    CALL tinyclick_click_after;
    SP += 12;
    P1.H = click_kept;
    P1.L = click_kept;
    R1 = [P1];
    RETS = R1;
    (R7:0, P5:0) = [SP++];
    ASTAT = [SP++];
    RTS;
.size tinyclick_click_b, .-tinyclick_click_b

/* Zeroed data, which the loader clears when it loads the pack. The rooms: the bytes a trampoline copies (twelve for
 * the first routine, eight for the second) and the eight of the jump back, filled by the loader when it applies the
 * table. click_kept: the caller's return address, and the room to call. */
.section .bss
.balign 4
.global click_room_a
.type click_room_a, STT_OBJECT
click_room_a:
    .space 20
.size click_room_a, .-click_room_a
.global click_room_b
.type click_room_b, STT_OBJECT
click_room_b:
    .space 16
.size click_room_b, .-click_room_b
.type click_kept, STT_OBJECT
click_kept:
    .space 8
.size click_kept, .-click_kept
