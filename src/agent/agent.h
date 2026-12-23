// The commands with which somebody makes a game without a window: a coding agent, a test, a person in a shell. They step the
// same Session as the window does (PRD R14). What they print is a contract: docs/modules/agent.md.
#ifndef QGE_AGENT_H
#define QGE_AGENT_H
#include <stdbool.h>

int  agent_main(int argc, char **argv);          // new, check, play, shot, state, api, help. argv as main has it. 0 = OK, 1 = the game or a file has a mistake, 2 = the command was not right
bool agent_note_program(const char *project);    // writes <project>/.qge/program, where the project's AGENTS.md says the program can be found
#endif
