// Nested, parallel state machine for the runnable example.
//
// `state run:` opens a composite state; its two `| { … }` blocks are parallel
// regions, both active while `run` is active. Entering `run` activates every
// region; a dispatched event reaches each active region (deepest match first,
// bubbling up through the parents), so one event can advance several regions.
// `[*]` is the enclosing scope's entry, `[any]` a catch-all fallback.
sm Machine {
    [*] -> run : start / log_start
    state run:
    | {
        [*] -> playing : play / log_play
        playing -> [*] : stop [can_stop] / log_stopped
        // Runs when the guarded transition above does not — the two `stop` rows
        // are alternatives in definition order, not parallel branches.
        playing -> [*] : stop / log_wont_stop
    }
    | {
        [*] -> listening : capture / log_capture
        listening -> [*] : stop / log_done
    }
    run -> [*] : finish / log_finish
    [any] -> [current] / log_unexpected
}

#[str] enum Machine::State;
#[str] enum Machine::Event;
