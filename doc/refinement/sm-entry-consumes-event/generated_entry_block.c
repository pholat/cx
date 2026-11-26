/* Verbatim tail of the generated process_event() for `sm Fp` in the session.
 * Every state's transitions are tested first; the entry state is last and has
 * no event test at all. Anything dispatched while the machine sits in `entry`
 * therefore falls through the whole table and is spent on the entry move. */

    if (m->state == Fp__state__wait_etx) {
        if (event == Fp__event__byte_in) {
            if (m->guard_is_etx && m->guard_is_etx(m, Fp__state__wait_etx, Fp__state__wait_stx, event)) {
                if (m->action_complete) m->action_complete(m, Fp__state__wait_etx, Fp__state__wait_stx, event);
                m->state = Fp__state__wait_stx;
                return;
            }
        }
        if (event == Fp__event__byte_in) {
            if (m->action_mark_error) m->action_mark_error(m, Fp__state__wait_etx, Fp__state__wait_stx, event);
            m->state = Fp__state__wait_stx;
            return;
        }
    }
    if (m->state == Fp__state__entry) {
        {
            m->state = Fp__state__wait_stx;
            return;
        }
    }
}
