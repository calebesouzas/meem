# How/What the code base should be/have
- Async runtime = tokio
- Text buffer = ropey
- UI + input = ratatui + crossterm
- State Machine Design
- Action-based keymaps
- Single Owner Rule
- Channel Only Async (for heavy tasks)
