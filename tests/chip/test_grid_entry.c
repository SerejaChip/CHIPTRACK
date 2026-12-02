#include "chip.h"
#include <assert.h>
#include <stdio.h>

static CtState state;
static void knob(unsigned encoder, int delta) {
    CtInput input = {0};
    input.encoders[encoder] = (int16_t)delta;
    ct_input(&state, &input);
}
static void tap(unsigned button) {
    CtInput input = {0};
    input.buttons = 1U << button;
    ct_input(&state, &input);
    input.buttons = 0;
    ct_input(&state, &input);
}
static void start(unsigned page) {
    ct_init(&state);
    ct_new_project(&state.project);
    ct_loaded(&state);
    state.page = page;
    state.bundle_edit = state.test_active = state.arp_active = 0;
    state.track = state.phrase = state.chain = state.row = state.song_edit = state.cursor_col = 0;
}
static void notes(void) {
    for (unsigned encoder = 2; encoder <= 4; ++encoder) {
        for (int direction = -1; direction <= 1; direction += 2) {
            start(CT_PHRASE_PAGE);
            knob(2, 5); /* The first note retains the existing C5 starting point. */
            assert(state.project.phrase[0][0].note == 65);
            unsigned instrument = state.project.phrase[0][0].instrument;
            assert(instrument < CT_INSTRUMENTS);
            knob(5, 1);
            knob(encoder, direction * 3);
            assert(state.project.phrase[0][1].note == 65);
            assert(state.project.phrase[0][1].instrument == instrument);
            knob(encoder, direction);
            unsigned expected = 65 + direction * (encoder == 4 ? 12 : 1);
            assert(state.project.phrase[0][1].note == expected);
            knob(5, 1);
            knob(2, -1);
            assert(state.project.phrase[0][2].note == expected);
            assert(state.project.phrase[0][2].instrument == instrument);
            knob(5, 1);
            tap(CT_GLO);
            assert(state.project.phrase[0][3].note == expected);
        }
    }
    puts("PASS PHRASE: K1/K2/K3 reuse the last note on first turn, then adjust; GLO and instrument links preserved");
}
static void references(void) {
    start(CT_SONG_PAGE);
    tap(CT_GLO);
    assert(CT_SONG_AT(&state.project, 0, 0) == 0);
    knob(4, 7);
    assert(CT_SONG_AT(&state.project, 0, 0) == 7);
    knob(5, 1);
    knob(4, -3);
    assert(CT_SONG_AT(&state.project, 1, 0) == 7);
    knob(4, -1);
    assert(CT_SONG_AT(&state.project, 1, 0) == 6);
    knob(1, 1); /* The last SONG number follows across tracks. */
    knob(4, 1);
    assert(CT_SONG_AT(&state.project, 1, 1) == 6);
    knob(5, 1);
    tap(CT_GLO);
    assert(CT_SONG_AT(&state.project, 2, 1) == 6);

    for (unsigned encoder = 0; encoder <= 4; encoder += 4) {
        start(CT_CHAIN_PAGE);
        tap(CT_GLO);
        assert(CT_CHAIN_AT(&state.project, 0)[0].phrase == 0);
        knob(4, 9);
        assert(CT_CHAIN_AT(&state.project, 0)[0].phrase == 9);
        knob(5, 1);
        knob(encoder, 3);
        assert(CT_CHAIN_AT(&state.project, 0)[1].phrase == 9);
        knob(encoder, -1);
        assert(CT_CHAIN_AT(&state.project, 0)[1].phrase == 8);
        knob(5, 1);
        tap(CT_GLO);
        assert(CT_CHAIN_AT(&state.project, 0)[2].phrase == 8);
    }
    puts("PASS SONG/CHAIN: first empty-cell turn repeats last reference; later turns adjust; GLO preserved");
}
static void commands(void) {
    start(CT_PHRASE_PAGE);
    state.cursor_col = 2;
    knob(2, 1);
    unsigned command = state.project.phrase[0][0].fx;
    assert(command && state.project.phrase[0][0].value == 0);
    knob(3, 1);
    assert(state.project.phrase[0][0].value == 0x10);
    knob(5, 1);
    knob(4, 1);
    assert(state.project.phrase[0][1].fx == command);
    assert(state.project.phrase[0][1].value == 0);
    puts("PASS command entry still repeats the command with value 00");
}
int main(void) {
    notes(); references(); commands();
    return 0;
}
