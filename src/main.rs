use std::io::stdout;
use crossterm::{
  event::{self, Event, KeyEvent, KeyEventKind, KeyModifiers, KeyCode},
  terminal::{self, ClearType},
  style::{self, Print},
  execute, cursor};
use ratatui::{DefaultTerminal, Frame};
use ratatui::prelude::*;

enum Mode
{
  Insert,
  Navigate,
  Sequence,
}

#[derive(Clone, Copy)]
struct Cursor
{
  x: u16,
  y: u16,
}

struct Meem
{
  mode: Mode,
  action: Action,
  text: Vec<String>,
  line_i: usize,
  curs: Vec<Cursor>,
  size_x: u16,
  size_y: u16,
}
impl Meem
{
  pub fn new() -> Self
  {
    let size = terminal::size().unwrap_or((0, 0));
    Self {
      mode: Mode::Insert,
      action: Action::None,
      text: vec![String::new()],
      curs: vec![Cursor{x: 0, y: 0}],
      line_i: 0,
      size_x: size.0,
      size_y: size.1,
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
  pub fn set_size(&mut self, size: (u16, u16))
  {
    self.size_x = size.0;
    self.size_y = size.1;
  }
  pub fn get_size(&self) -> (u16, u16)
  {
    (self.size_x, self.size_y)
  }
  pub fn cursor(&self) -> Cursor
  {
    self.curs[0]
  }
  pub fn cursor_reset(&mut self, new_cursor: Cursor)
  {
    self.curs[0] = new_cursor;
  }
  pub fn cursor_mut(&mut self) -> &mut Cursor
  {
    &mut self.curs[0]
  }
}

#[derive(Clone, Copy)]
enum Direction
{
  Up, Down, Left, Right
}

#[derive(Clone, Copy)]
enum Action
{
  None,
  Move(Direction),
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
      // execute!(stdout(), terminal::Clear(ClearType::All));
      terminal.draw(|frame: &mut Frame| render(frame, &meem))?;
      let event = crossterm::event::read()?;
      let mut cur = meem.cursor();
      match event
      {
        Event::Key(KeyEvent {
          code: KeyCode::Char(' '),
          kind: KeyEventKind::Press,
          modifiers: KeyModifiers::CONTROL,
          ..
        }) => // CTRL + Space
        {
          meem.mode = Mode::Sequence;
        }
        Event::Key(KeyEvent {
          code: KeyCode::Char(byte),
          kind,
          ..
        }) if kind != KeyEventKind::Release => // simple character press
        {
          match meem.mode
          {
            Mode::Insert =>
            {
              meem.line_mut().push(byte);
              cur.x += 1;
            }
            Mode::Navigate =>
            {
              meem.action = match byte
              {
                'd' => Action::Move(Direction::Left),
                'f' => Action::Move(Direction::Down),
                'j' => Action::Move(Direction::Up),
                'k' => Action::Move(Direction::Right),
                _ => Action::None,
              }
            }
            Mode::Sequence => todo!(),
          }
        }
        Event::Key(KeyEvent{code, kind, ..}) if kind == KeyEventKind::Press => // any other key press
        {
          match code
          {
            KeyCode::Esc =>
            {
              match meem.mode
              {
                Mode::Navigate => break Ok(()),
                Mode::Insert =>
                {
                  meem.mode = Mode::Navigate;
                }
                Mode::Sequence => todo!(),
              }
            }
            KeyCode::Backspace =>
            {
              if meem.line().len() == 0
              {
                meem.line_pop();
                if cur.y > 0
                {
                  cur.y -= 1;
                }
                cur.x = meem.line().len() as u16;
              }
              else
              {
                let _ = meem.line_mut().pop();
                cur.x -= 1;
              }
            }
            KeyCode::Enter =>
            {
              match meem.mode
              {
                Mode::Insert =>
                {
                  meem.line_push();
                  cur.y += 1;
                  cur.x = 0;
                }
                Mode::Navigate => meem.mode = Mode::Insert,
                Mode::Sequence => todo!(),
              }
            }
            _ => {}
          }
        }
        _ => {}
      } // event handling

      meem.cursor_reset(cur);
      let size = meem.get_size();
      let size_x = size.0;
      let size_y = size.1;

      match meem.action
      {
        Action::None => {}
        Action::Move(direction) =>
        {
          match direction
          {
            Direction::Up => {
              if cur.y > 0
              {
                cur.y -= 1;
              }
            }
            Direction::Down => {
              if cur.y < size_y
              {
                cur.y += 1;
              }
            }
            Direction::Left => {
              if cur.x > 0
              {
                cur.x -= 1;
              }
            }
            Direction::Right => {
              if cur.x < size_x
              {
                cur.x += 1;
              }
            }
          }
        }
      } // action handling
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

  match meem.mode
  {
    Mode::Insert => buf.set_string(0, area.height - 2, "-- INSERT --", Style::default()),
    Mode::Navigate => buf.set_string(0, area.height - 2, "-- NAVIGATE --", Style::default()),
    Mode::Sequence => todo!(),
  }

  let cur = meem.cursor();
  frame.set_cursor_position((cur.x, cur.y));
}
