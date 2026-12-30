use std::io::stdout;
use crossterm::{
  event::{self, Event, KeyEvent, KeyEventKind, KeyCode},
  terminal::{self, ClearType},
  style::{self, Print},
  execute, cursor};
use ratatui::{DefaultTerminal, Frame};
use ratatui::prelude::*;

struct Meem
{
  text: Vec<String>,
  line_i: usize,
}
impl Meem
{
  pub fn new() -> Self
  {
    Self {
      text: vec![String::new()],
      line_i: 0,
    }
  }
  pub fn line(&self) -> &String
  {
    &self.text[self.line_i]
  }
  pub fn line_mut(&mut self) -> &mut String
  {
    &mut self.text[self.line_i]
  }
  pub fn line_push(&mut self)
  {
    self.text.push(String::new());
    self.line_i += 1;
  }
  pub fn line_pop(&mut self)
  {
    if self.text.len() > 0 && self.line_i > 0
    {
      self.text.pop();
      self.line_i -= 1;
    }
  }
  pub fn line_count(&self) -> usize
  {
    self.text.len()
  }
}

fn main() -> color_eyre::Result<()>
{
  color_eyre::install()?;

  let mut meem = Meem::new();

  ratatui::run(
  |terminal: &mut DefaultTerminal| -> std::io::Result<()>
  {
    let _ = execute!(stdout(), cursor::SetCursorStyle::SteadyBlock);
    let _ = terminal.show_cursor();
    loop
    {
      terminal.draw(|frame: &mut Frame| render(frame, &meem))?;
      match crossterm::event::read()?
      {
        Event::Key(KeyEvent {
          code: KeyCode::Char(byte), 
          kind: KeyEventKind::Press,
          ..
        }) => // simple character press
        {
          meem.line_mut().push(byte);
        }
        Event::Key(ev) =>
        {
          match ev.code
          {
            KeyCode::Esc => break Ok(()),
            KeyCode::Backspace =>
            {
              if meem.line().len() == 0
              {
                meem.line_pop();
              }
              else
              {
                let _ = meem.line_mut().pop();
              }
            }
            KeyCode::Enter =>
            {
              meem.line_push();
            }
            _ => {}
          }
        }
        _ => {}
      }
    }
  }
  )?;
  Ok(())
}

fn render(frame: &mut Frame, meem: &Meem)
{
  let area = frame.area();
  let buf = frame.buffer_mut();

  for i in 0..meem.text.len()
  {
    buf.set_string(
      0, i as u16,
      meem.text[i].as_str(),
      Style::default()
    );
  }

  let cursor_x = area.x + meem.line().len() as u16;
  let cursor_y = meem.line_count() as u16 - 1;
  frame.set_cursor_position((cursor_x, cursor_y));
}
