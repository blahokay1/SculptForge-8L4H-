---
fixed: **AI tools in live mode**: commands run in the open window answer with the structured result their tool list
  promises, so clients that check it (the official MCP SDK among them) no longer report a failed call after the step
  was already done.
changed: **AI tools (MCP)**: a call with a parameter the tool doesn't take, a value of the wrong type or `arguments`
  that aren't an object is now refused with the reason, instead of running with the default. A number or true / false
  given for a text parameter is used as that text.
changed: **Commands**: when a number you give is brought into the range the command takes, the result says so
  (`subdivisions 99 is out of range: used 8`).
testers:
  - Any OS: connect an AI tool to the open window (Help > Connect an AI tool...), ask it to make a sphere and report the triangle count; no tool call fails with "did not return structured content".
  - Any OS: in the console run `new_sphere subdivisions=99`; the sphere is made and the result says 99 is out of range, used 8.
---
cli/McpServer.cpp and app/PanelAiLink.cpp check arguments with core/Commands.h fitArgs; scripts, the console, macros
and Python keep CommandRegistry::execute's lenient reading. Range notes come from clampArg, which replaced
std::clamp where a command clamps an argument directly (a clamp of a computed expression still says nothing).
Tests: tests/test_mcp_args.cpp, tests/ui/ai_live.sfui.
