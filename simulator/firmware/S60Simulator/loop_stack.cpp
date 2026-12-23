#include <Arduino.h>
// SD verification + ELF relocation have deeper call chains than ordinary UI.
SET_LOOP_TASK_STACK_SIZE(16384);
