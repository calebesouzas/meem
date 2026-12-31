#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#define TB_IMPL
#include "termbox2.h"

#define NOB_IMPLEMENTATION
#define NOB_NO_ECHO
#include "nob.h"

#define FLAG_IMPLEMENTATION
#include "flag.h"

// MEEM TEXT MACROS
#define MEEM_MAX_LINE_SIZE 1024

// MEEM TEXT TYPES
typedef struct {
  char buffer[MEEM_MAX_LINE_SIZE];
  int index, length;
} MeemLine;

// MEEM FILE MACROS
#ifdef PATH_MAX
#define MEEM_PATH_SIZE PATH_MAX
#else
#define MEEM_PATH_SIZE 4096
#endif

#define MEEM_FILE_INVALID -1

// MEEM FILE TYPES
typedef struct {
  FILE *read;
  FILE *write;
  struct {
    MeemLine *items;
    int count, capacity;
  } lines;
  int id;
} MeemFile;

// MEEM FILE DECLARATIONS
void meem_file_close(MeemFile *file);
bool meem_file_open(const char *path);

// MEEM STATE TYPES
typedef enum {
  MEEM_LOG_INFO = 0,
  MEEM_LOG_NOTE,
  MEEM_LOG_WARN,
  MEEM_LOG_ERROR,
  MEEM_LOG_FATAL,
  MEEM_LOG_DEBUG,
} MeemLogLevel;

typedef enum {
  MEEM_EXIT_SUCCESS = 0,
  MEEM_EXIT_FAILURE,
  MEEM_EXIT_PANIC,
} MeemExitCode;

typedef enum {
  MEEM_MODE_INSERT = 0,
  MEEM_MODE_NAVIGATE,
  MEEM_MODE_SEQUENCE,
} MeemMode;

// MEEM MOTIONS
typedef enum {
  MEEM_MOTION_LEFT  = 'd',
  MEEM_MOTION_DOWN  = 'f',
  MEEM_MOTION_UP    = 'j',
  MEEM_MOTION_RIGHT = 'k',
} MeemMotion;

// MEEM SEQUENCE
#define MEEM_SEQ_WAIT_MS 1000
#define MEEM_SEQ_MAX_LENGTH 4
#define MEEM_SEQ_OPT_BUF_SIZE 26

const char *meem_sequences[] = {
  // editor
  ['e'] =
    "q" // quit
  ,
  // text
  ['t'] =
    "i"  // insert
  ,
};

#define MEEM_SEQ_LEVEL_NONE -1

void meem_seq_pop(void);
void meem_seq_cancel(void);
bool meem_seq_finish(void);
bool meem_seq_push(char byte);
uint32_t meem_seq_hash(void);

// MEEM CURSOR TYPES
typedef struct {
  int x, y;
  uintattr_t fg, bg;
} MeemCursor;

// MEEM STRUCT
typedef struct {
  struct {
    MeemFile *items;
    int count, capacity;
  } files;
  FILE *log_file;
  int screen_width;
  int screen_height;
  bool should_quit;
  char app_folder[MEEM_PATH_SIZE];
  char bottom_line[MEEM_MAX_LINE_SIZE];
  struct tb_event event;
  MeemMode mode;
  char seq_string[MEEM_SEQ_MAX_LENGTH + 1];
  int seq_point;
  int seq_level;
  bool seq_finish;
  size_t seq_finish_tick;
  int prefered_column;
  MeemCursor cursor;
  size_t ticks;
} Meem;
Meem meem = {0};

// MEEM COLOR MACROS

// r,g,b = range 0 to 5, both inclusive
#define meem_256_color(r, g, b) (16 + 36*(r) + 6*(g) + (b))

// level = range 0 to 23, both inclusive
#define meem_256_gray(level) (232 + (level))

// MEEM HELPER FUNCTIONS AND MACROS

bool meem_present(void)
{
  return tb_present() == TB_OK;
}

bool meem_print(int x, int y, uintattr_t fg, uintattr_t bg, const char *str)
{
  return tb_print(x, y, fg, bg, str) == TB_OK;
}

bool meem_printf(int x, int y, uintattr_t fg, uintattr_t bg, const char *str)
{
  return tb_printf(x, y, fg, bg, str) == TB_OK;
}

bool meem_set_cell(int x, int y, uint32_t ch, uintattr_t fg, uintattr_t bg)
{
  return tb_set_cell(x, y, ch, fg, bg) == TB_OK;
}

int meem_width(void)
{
  return meem.screen_width;
}

#define meem_left_cell_limit() 0

int meem_right_cell_limit(void)
{
  return meem.screen_width - 1;
}

int meem_height(void)
{
  return meem.screen_height;
}

int meem_bottom_height(void)
{
  return meem.screen_height - 1;
}

#define meem_top_height() 0

struct tb_event *meem_wait_event(void)
{
  tb_poll_event(&meem.event);
  return &meem.event;
}

struct tb_event *meem_peek_event(int timeout_ms)
{
  tb_peek_event(&meem.event, timeout_ms);
  return &meem.event;
}

// MEEM TIME FUNCTIONS
bool meem_date_print(char *buffer, size_t size)
{
  time_t now = time(NULL);
  if (now < 0)
    return false;

  struct tm *local = localtime(&now);
  if (local == NULL)
    return false;

  if (strftime(buffer, size, "%Y-%m-%d %H:%M", local) == 0)
    return false;

  return true;
}

// MEEM STATE MACROS AND FUNCTIONS
const char *meem_const_log_strings[] = {
  [MEEM_LOG_INFO] = "INFO",
  [MEEM_LOG_NOTE] = "NOTE",
  [MEEM_LOG_WARN] = "WARN",
  [MEEM_LOG_ERROR] = "ERROR",
  [MEEM_LOG_FATAL] = "FATAL",
  [MEEM_LOG_DEBUG] = "DEBUG",
};

const uintattr_t meem_const_log_colors[] = {
  [MEEM_LOG_INFO] = meem_256_gray(19),
  [MEEM_LOG_NOTE] = meem_256_color(0, 5, 5),
  [MEEM_LOG_WARN] = meem_256_color(5, 2, 0),
  [MEEM_LOG_ERROR] = meem_256_color(5, 1, 0),
  [MEEM_LOG_FATAL] = meem_256_color(4, 0, 0),
  [MEEM_LOG_DEBUG] = meem_256_color(0, 1, 5),
};

__attribute__((format(printf, 3, 4)))
void meem_log(MeemLogLevel level, bool on_screen, const char *format, ...)
{
  if (meem.log_file == NULL)
    return;

  char date[32] = {0};
  if (!meem_date_print(date, sizeof(date)))
    return;

  va_list args;
  va_start(args, format);

  fprintf(meem.log_file, "%s [%s]:", date, meem_const_log_strings[level]);

  vsnprintf(meem.bottom_line, sizeof(meem.bottom_line), format, args);

  vfprintf(meem.log_file, format, args);
  if (on_screen)
  {
    meem_print(0, meem_bottom_height(), meem_256_color(5, 0, 0), meem_256_gray(0), meem.bottom_line);
  }

  va_end(args);
}

#define meem_error(...) meem_log(MEEM_LOG_ERROR, true, __VA_ARGS__)

#define meem_panic(...)\
do\
{\
  meem_log(MEEM_LOG_FATAL, true, __VA_ARGS__);\
  meem_wait_event();\
  meem_exit(MEEM_EXIT_PANIC);\
} while (0)

#define meem_assert(condition)\
do\
{\
  if (!(condition))\
    meem_panic("assertion \"%s\" failed", #condition);\
} while (0)

void meem_quit(void)
{
  if (meem.log_file != NULL)
    fclose(meem.log_file);

  nob_da_foreach(MeemFile, file, &meem.files)
  {
    meem_file_close(file);
  }
  tb_shutdown();
}

__attribute__((noreturn))
void meem_exit(int code)
{
  meem_quit();
  exit(code);
}


// MEEM FILE FUNCTIONS

bool meem_file_open(const char *path)
{
  bool result = true;

  size_t length = strlen(path);
  size_t temp_length = length + sizeof(".#");

  char *temp_path = alloca(temp_length); // runtime known stack allocation amount
  snprintf(temp_path, temp_length, "%s.#", path);

  MeemFile file = {0};

  nob_da_reserve(&file.lines, 256);
  if (file.lines.items == NULL)
  {
    // use `goto` trick if allocated some resource before this line
    return false;
  }
  memset(file.lines.items, 0, 256 * sizeof(file.lines.items[0]));
  file.lines.count = 1;

  file.read = fopen(path, "r");
  if (file.read == NULL)
  {
    result = false;
    goto free_lines;
  }

  char buf[MEEM_MAX_LINE_SIZE] = {0};
  for (size_t i = 0; fgets(buf, sizeof(buf), file.read) != NULL; i++)
  {
    nob_da_reserve(&file.lines, i);
    strcpy(file.lines.items[i].buffer, buf);
  }

  file.write = fopen(temp_path, "w");
  if (file.write == NULL)
  {
    result = false;
    goto close_read;
  }

  file.id = meem.files.count;
  nob_da_append(&meem.files, file);

  if (false) // reachable by the `goto`s
  {
close_read:
    fclose(file.read);
free_lines:
    free(file.lines.items);
  }

  return result;
}

void meem_file_close(MeemFile *file)
{
  fclose(file->read);
  fclose(file->write);
  nob_da_free(file->lines);
  file->id = MEEM_FILE_INVALID;
}

// MEEM TEXT FUNCTIONS
bool meem_write(char byte)
{
  MeemFile *file = &meem.files.items[0];
  MeemLine *line = &file->lines.items[meem.cursor.y];

  if (line->length >= sizeof(line->buffer))
    return false;

  char content[sizeof(line->buffer)] = {0};
  sprintf(content, "%.*s", line->length, line->buffer);

  line->buffer[meem.cursor.x] = byte;
  strncpy(line->buffer + meem.cursor.x + 1, content + meem.cursor.x, MEEM_MAX_LINE_SIZE);

  line->length++;
  meem.cursor.x++;
  meem.prefered_column++;
  return true;
}

bool meem_delete(void)
{
  MeemFile *file = &meem.files.items[0];
  MeemLine *line = &file->lines.items[meem.cursor.y];

  if (file->lines.count <= 1 && line->length == 0) // single and empty line
    return false;
  else if (meem.cursor.x == 0 && meem.cursor.y == 0)
    return false;
  else if (line->length == 0 || meem.cursor.x == 0)
  {
    MeemLine *below = line;
    line--;

    file->lines.count--;
    meem.cursor.x = line->length;
    meem.cursor.y--;

    if (snprintf(
          line->buffer + line->length,
          MEEM_MAX_LINE_SIZE - line->length,
          "%s", below->buffer)
        == 0)
      return false;

    line->length += below->length;
    meem_assert(line->length < MEEM_MAX_LINE_SIZE);
    return true;
  }

  meem.cursor.x--;
  line->length--;
  meem.prefered_column--;

  for (int i = meem.cursor.x; i < line->length + 1; i++)
    line->buffer[i] = line->buffer[i + 1];

  return true;
}

bool meem_line_new(void)
{
  MeemFile *file = &meem.files.items[0];
  nob_da_append(&file->lines, (MeemLine){0});
  if (file->lines.items == NULL)
    return false;

  MeemLine *line = &nob_da_last(&file->lines);
  line->index = file->lines.count - 1;

  meem.cursor.x = 0;
  // TODO: handle line count higher than terminal height
  meem.cursor.y++;
  return true;
}

// MEEM CURSOR FUNCTIONS
int meem_cursor_up_limit(void)
{
  return meem_top_height();
}

int meem_cursor_right_limit(void)
{
  int xmax = meem_right_cell_limit();
  MeemLine line = meem.files.items[0].lines.items[meem.cursor.y];
  if (xmax > line.length)
    xmax = line.length;

  return xmax;
}

int meem_cursor_left_limit(void)
{
  return meem_left_cell_limit();
}

int meem_cursor_down_limit(void)
{
  int ymax = meem_bottom_height();
  if (ymax > meem.files.items[0].lines.count - 1)
    ymax = meem.files.items[0].lines.count - 1;

  return ymax;
}

void meem_cursor_set_ideal_column(void)
{
  MeemCursor *cursor = &meem.cursor;
  MeemLine line = meem.files.items[0].lines.items[meem.cursor.y];
  cursor->x = meem.prefered_column;

  if (line.length < cursor->x)
    cursor->x = line.length;
}

bool meem_cursor_move(MeemMotion motion)
{
  switch (motion)
  {
    case MEEM_MOTION_UP:
      if (meem.cursor.y > meem_cursor_up_limit())
      {
        meem.cursor.y--;
        meem_cursor_set_ideal_column();
      }
      break;
    case MEEM_MOTION_DOWN:
      if (meem.cursor.y < meem_cursor_down_limit())
      {
        meem.cursor.y++;
        meem_cursor_set_ideal_column();
      }
      break;
    case MEEM_MOTION_LEFT:
      if (meem.cursor.x > meem_cursor_left_limit())
      {
        meem.cursor.x--;
        meem.prefered_column = meem.cursor.x;
      }
      break;
    case MEEM_MOTION_RIGHT:
      if (meem.cursor.x < meem_cursor_right_limit())
      {
        meem.cursor.x++;
        meem.prefered_column = meem.cursor.x;
      }
      break;
  }
  return true;
}

// MEEM DRAW FUNCTIONS
void meem_draw_bottom_line(uintattr_t color)
{
  meem_print(0, meem_bottom_height() - 1, color, meem_256_gray(0), meem.bottom_line);
}

void meem_draw_sequence(uintattr_t color)
{
  meem_print(0, meem_bottom_height() - 2, color, meem_256_gray(0), meem.seq_string);
}

bool meem_draw_file(int index)
{
  MeemFile *file = &meem.files.items[index];

  for (int i = 0; i < file->lines.count; i++)
  {
    MeemLine *line = &file->lines.items[i];
    char content[sizeof(line->buffer)];
    sprintf(content, "%.*s", line->length, line->buffer);

    meem_print(0, line->index, meem_256_gray(23), meem_256_gray(0), content);
  }
  return true;
}

bool meem_draw_cursor(void)
{
  struct tb_cell *cursor_cell;
  tb_get_cell(meem.cursor.x, meem.cursor.y, true, &cursor_cell);

  meem_set_cell(meem.cursor.x, meem.cursor.y, cursor_cell->ch, meem.cursor.fg, meem.cursor.bg);

  return true;
}

// MEEM STATE FUNCTIONS
__attribute__((noreturn))
void meem_exit(int code);

void meem_mode_set_ins(void)
{
  meem.mode = MEEM_MODE_INSERT;
  memset(meem.bottom_line, 0, sizeof(meem.bottom_line));
  sprintf(meem.bottom_line, "-- INSERT --");
}

void meem_mode_set_nav(void)
{
  meem.mode = MEEM_MODE_NAVIGATE;
  memset(meem.bottom_line, 0, sizeof(meem.bottom_line));
  sprintf(meem.bottom_line, "-- NAVIGATE --");
}

void meem_mode_set_seq(void)
{
  meem.mode = MEEM_MODE_SEQUENCE;
  memset(meem.bottom_line, 0, sizeof(meem.bottom_line));
  sprintf(meem.bottom_line, "-- SEQUENCE --");
}

bool meem_init(void)
{
  if (tb_init() != TB_OK)
  {
    fprintf(stderr, "meem: failed to initialize termbox2!\n");
    // can't call `meem_error()`
    return false;
  }

  meem.screen_width = tb_width();
  meem.screen_height = tb_height();

  if (tb_set_output_mode(TB_OUTPUT_256) != TB_OK)
  {
    meem_error("failed to change terminal mode to 256color");
    return false;
  }

  tb_clear();
  tb_hide_cursor();
  meem.cursor.bg = meem_256_gray(23);
  meem.cursor.fg = meem_256_gray(0);

  meem_mode_set_ins();
  meem_draw_bottom_line(meem_256_gray(23));

  // TODO: remove after implementing file opening
  if (!meem_file_open("./meem.txt"))
    meem_panic("failed to open temp file");

  char date[32] = {0};
  if (!meem_date_print(date, sizeof(date)))
    goto skip_time_related;

  char *xdg_data = getenv("XDG_DATA_HOME");
  if (xdg_data != NULL && xdg_data[0] != '\0')
  {
    snprintf(meem.app_folder, sizeof(meem.app_folder), "%s/meem", xdg_data);
  }
  else
  {
    char *home = getenv("HOME");
    meem_assert(home != NULL && home[0] != '\0');

    snprintf(meem.app_folder, sizeof(meem.app_folder), "%s/.local/share/meem", home);
  }

  if (!nob_mkdir_if_not_exists(meem.app_folder))
  {
    meem_panic("failed to make app folder: \"%s\"", meem.app_folder);
  }

  char log_dir_path[MEEM_PATH_SIZE] = {0};
  snprintf(log_dir_path, MEEM_PATH_SIZE, "%s/logs", meem.app_folder);

  if (!nob_mkdir_if_not_exists(log_dir_path))
  {
    meem_panic("failed to make logs folder");
  }

  char log_file_path[MEEM_PATH_SIZE] = {0};
  snprintf(log_file_path, MEEM_PATH_SIZE, "%s/%s.txt", log_dir_path, date);

  errno = 0;
  meem.log_file = fopen(log_file_path, "w");
  if (meem.log_file == NULL && errno != 0)
  {
    meem_panic("failed to open/create log file: \"%s\", will use screen only", strerror(errno));
  }

skip_time_related:
  return true;
}

void meem_update(void)
{
  meem.ticks++;
  tb_clear();

  // TODO: move to TB_EVENT_RESIZE handler
  meem.screen_width = tb_width();
  meem.screen_height = tb_height();

  struct tb_event *event = meem.mode == MEEM_MODE_SEQUENCE?
    meem_peek_event(MEEM_SEQ_WAIT_MS) : meem_wait_event();
  uint32_t rune = 0;
  char byte = 0;

  uint32_t key = 0;

  switch (event->type)
  {
    case TB_EVENT_KEY:
      if (event->key != 0 && event->ch == 0)
      {
        key = event->key;
      }
      else if (event->key == 0 && event->ch != 0)
      {
        rune = event->ch;
        // TODO: handle modifiers

        byte = (char) (rune & 0xFF);
        if (tb_utf8_char_length(byte) != 1)
          byte = 0; // do not corrupt!
      }
      break;
    case TB_EVENT_RESIZE:
      // TODO: handle screen resize
      break;
    case TB_EVENT_MOUSE: break; // will not do anything with mouse
  }

  uintattr_t color = meem_256_gray(23);
  switch (meem.mode)
  {
    case MEEM_MODE_INSERT:
      if (byte != 0)
        meem_write(byte);
      else if (key != 0)
      {
        switch (key)
        {
          case TB_KEY_ESC:
            meem_mode_set_nav();
            break;
          case TB_KEY_BACKSPACE:
          case TB_KEY_BACKSPACE2:
            meem_delete();
            break;
          case TB_KEY_ENTER:
            meem_line_new();
            break;
          case TB_KEY_ARROW_UP:
            meem_cursor_move(MEEM_MOTION_UP);
            break;
          case TB_KEY_ARROW_DOWN:
            meem_cursor_move(MEEM_MOTION_DOWN);
            break;
          case TB_KEY_ARROW_LEFT:
            meem_cursor_move(MEEM_MOTION_LEFT);
            break;
          case TB_KEY_ARROW_RIGHT:
            meem_cursor_move(MEEM_MOTION_RIGHT);
            break;
        }
      }
      break;
    case MEEM_MODE_NAVIGATE:
      if (key != 0)
      {
        switch (key)
        {
          case TB_KEY_ENTER:
            meem_mode_set_ins();
            break;
          case TB_KEY_ESC:
            meem.should_quit = true;
            break;
          case TB_KEY_SPACE:
            goto change_to_sequence;
        }
      }
      else
      {
        switch (byte)
        {
          case MEEM_MOTION_UP:
          case MEEM_MOTION_DOWN:
          case MEEM_MOTION_LEFT:
          case MEEM_MOTION_RIGHT:
            meem_cursor_move(byte);
            break;
change_to_sequence:
          case ' ':
            meem_mode_set_seq();
            break;
        }
      }
      break;
    case MEEM_MODE_SEQUENCE:
      switch (key)
      {
        case 0:
          if (!meem_seq_push(tolower(byte)))
            meem_seq_cancel();
          break;
        case TB_KEY_ENTER:
          color = meem_seq_finish()? meem_256_color(0, 5, 2) : meem_256_color(5, 2, 0);

          if (!meem.seq_finish && meem.ticks - meem.seq_finish_tick == 1)
          {
            memset(meem.seq_string, 0, MEEM_SEQ_MAX_LENGTH);
          }
          break;
        case TB_KEY_BACKSPACE:
        case TB_KEY_BACKSPACE2:
          meem_seq_pop();
          if (meem.seq_point == 0)
            meem_mode_set_ins();
          break;
        case TB_KEY_ESC:
          if (meem.seq_point > 0)
            meem_seq_cancel();
          break;
      }
      break;
  }

  meem_draw_file(0);
  meem_draw_cursor();
  if (meem.mode == MEEM_MODE_SEQUENCE)
    meem_draw_sequence(color);

  meem_draw_bottom_line(color);

  meem_present();
}
// MEEM SEQUENCE FUNCTIONS

void meem_seq_pop(void)
{
  meem.seq_string[meem.seq_point--] = '\0';
  if (meem.seq_point < 0)
    meem.seq_point = 0;
}

void meem_seq_cancel(void)
{
  memset(meem.seq_string, 0, sizeof(meem.seq_string));
  meem.seq_point = 0;
  meem.seq_level = MEEM_SEQ_LEVEL_NONE;
}

bool meem_seq_finish(void)
{
  // TODO: finish sequence
  meem.seq_finish_tick = meem.ticks;
  meem.seq_level = MEEM_SEQ_LEVEL_NONE;
  meem.seq_finish = false;

  return meem.seq_finish;
}

bool meem_seq_push(char byte)
{
  // TODO: properly handle sequence overflow
  if (meem.seq_point >= MEEM_SEQ_MAX_LENGTH)
    return false;

  meem.seq_string[meem.seq_point++] = byte;
  return true;
}

// MEEM ENTRY
#include <signal.h>
#include <unistd.h>

void meem_signal_handler(int signum)
{
  if (signum == SIGSEGV || signum == SIGABRT || signum == SIGFPE
      || signum == SIGILL || signum == SIGBUS)
  {
    meem_log(MEEM_LOG_FATAL, true, "caught signal %d", signum);
    meem_wait_event();
    meem_exit(128 + signum);
  }
}

void meem_signal_register(void)
{
  struct sigaction sa;
  sa.sa_handler = meem_signal_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;

  for (int sig = 1; sig < NSIG; sig++)
  {
    if (sig == SIGKILL || sig == SIGSTOP)
      continue;

    sigaction(sig, &sa, NULL);
  }
}

int main(void)
{
  meem_signal_register();

  if (!meem_init())
    return MEEM_EXIT_FAILURE;

  while (!meem.should_quit)
    meem_update();

  meem_quit();
  return MEEM_EXIT_SUCCESS;
}
