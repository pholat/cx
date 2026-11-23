// The machine *declarations* (the paired `.hx`): the generated enums, struct and
// prototypes. Its body-less sibling `fsm_paired.cx` supplies the function
// bodies, so the transition table is written once, here.
sm Machine {
    [*] -> idle : start / log_start
    idle -> running : go / log_go
}

void log_start(Machine *m, Machine::State from, Machine::State to, Machine::Event event);
void log_go(Machine *m, Machine::State from, Machine::State to, Machine::Event event);
