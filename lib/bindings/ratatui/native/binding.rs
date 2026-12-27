use std::{
    ffi::{c_char, CStr, CString},
    io::{self, IsTerminal, Stdout},
    panic::{catch_unwind, AssertUnwindSafe},
    ptr,
    sync::atomic::{AtomicBool, Ordering},
    time::{Duration, Instant},
};

use crossterm::{
    cursor::{Hide, Show},
    event::{self, Event, KeyCode, KeyEventKind, KeyModifiers},
    execute,
    style::ResetColor,
    terminal::{self, EnterAlternateScreen, LeaveAlternateScreen},
};
use ratatui::{
    backend::CrosstermBackend,
    buffer::Buffer,
    layout::{Constraint, Rect},
    style::{Color, Modifier, Style},
    widgets::{Block, BorderType, Borders, Gauge, List, ListState, Paragraph, Row, StatefulWidget,
              Table, TableState, Tabs, Widget, Wrap},
    Terminal,
};
use unicode_width::UnicodeWidthStr;

fn guarded<T>(failure: T, f: impl FnOnce() -> Option<T>) -> T {
    catch_unwind(AssertUnwindSafe(f)).ok().flatten().unwrap_or(failure)
}

pub struct Canvas {
    cells: Buffer,
    row: CString,
}

#[no_mangle]
pub extern "C" fn xl_tui_new(width: i32, height: i32) -> *mut Canvas {
    guarded(ptr::null_mut(), || {
        if !(1..=512).contains(&width) || !(1..=256).contains(&height) || width * height > 65535 {
            return None;
        }
        let area = Rect::new(0, 0, width as u16, height as u16);
        Some(Box::into_raw(Box::new(Canvas { cells: Buffer::empty(area), row: CString::default() })))
    })
}

#[no_mangle]
pub unsafe extern "C" fn xl_tui_free(frame: *mut Canvas) {
    if !frame.is_null() {
        drop(Box::from_raw(frame));
    }
}

#[no_mangle]
pub unsafe extern "C" fn xl_tui_clear(frame: *mut Canvas) {
    if let Some(frame) = frame.as_mut() {
        frame.cells.reset();
    }
}

fn style(color: i32, modifier: i32) -> Option<Style> {
    let fg = match color {
        -1 => Color::Reset,
        0..=255 => Color::Indexed(color as u8),
        _ => return None,
    };
    let attr = match modifier {
        0 => Modifier::empty(),
        1 => Modifier::BOLD,
        2 => Modifier::ITALIC,
        3 => Modifier::UNDERLINED,
        4 => Modifier::REVERSED,
        _ => return None,
    };
    Some(Style::default().fg(fg).add_modifier(attr))
}

#[no_mangle]
pub unsafe extern "C" fn xl_tui_draw(
    frame: *mut Canvas, widget: i32, x: i32, y: i32, width: i32, height: i32,
    text: *const c_char, option: i32, color: i32, modifier: i32,
) -> i32 {
    guarded(0, || {
        let buf = &mut frame.as_mut()?.cells;
        if text.is_null() || x < 0 || y < 0 || width < 1 || height < 1 ||
            x > i32::from(buf.area.width) - width || y > i32::from(buf.area.height) - height {
            return None;
        }
        let area = Rect::new(x as u16, y as u16, width as u16, height as u16);
        let data = CStr::from_ptr(text).to_str().ok()?;
        if data.len() > 65536 || data.chars().any(|ch| ch.is_control() &&
            !(ch == '\n' && matches!(widget, 1 | 2 | 3 | 5) || ch == '\t' && widget == 3)) {
            return None;
        }
        let base = style(color, modifier)?;
        let active = Style::default().add_modifier(Modifier::REVERSED | Modifier::BOLD);
        let items: Vec<_> = data.split('\n').collect();
        if matches!(widget, 2 | 3 | 5) &&
            (option < -1 || option >= items.len() as i32 || items.len() > 4096) {
            return None;
        }
        let selected = usize::try_from(option).ok();
        match widget {
            0 => {
                let border = match option {
                    0 => BorderType::Plain,
                    1 => BorderType::Rounded,
                    2 => BorderType::Double,
                    3 => BorderType::Thick,
                    _ => return None,
                };
                Block::default().borders(Borders::ALL).border_type(border)
                    .title(data).style(base).render(area, buf);
            }
            1 => Paragraph::new(data).style(base).wrap(Wrap { trim: false }).render(area, buf),
            2 => {
                let widget = List::new(items).style(base).highlight_style(active).highlight_symbol("> ");
                StatefulWidget::render(widget, area, buf, &mut ListState::default().with_selected(selected));
            }
            3 => {
                let cols = items[0].split('\t').count();
                if cols > 64 || items.iter().any(|s| s.split('\t').count() != cols) {
                    return None;
                }
                let widths = vec![Constraint::Ratio(1, cols as u32); cols];
                let rows = items.iter().map(|line| Row::new(line.split('\t')));
                let table = Table::new(rows, widths).style(base).row_highlight_style(active);
                StatefulWidget::render(table, area, buf, &mut TableState::default().with_selected(selected));
            }
            4 if (0..=100).contains(&option) => {
                let mut gauge = Gauge::default().gauge_style(base).percent(option as u16);
                if !data.is_empty() {
                    gauge = gauge.label(data);
                }
                gauge.render(area, buf);
            }
            5 => Tabs::new(items).style(base).highlight_style(active).select(selected).render(area, buf),
            _ => return None,
        }
        Some(1)
    })
}

// Skip the reserved cells following wide graphemes. Padding stays intact.
#[no_mangle]
pub unsafe extern "C" fn xl_tui_row(frame: *mut Canvas, index: i32) -> *const c_char {
    guarded(c"".as_ptr(), || {
        let frame = frame.as_mut()?;
        let y = u16::try_from(index).ok()?;
        if y >= frame.cells.area.height {
            return None;
        }
        let mut row = String::new();
        let mut x = 0;
        while x < frame.cells.area.width {
            let glyph = frame.cells[(x, y)].symbol();
            row.push_str(glyph);
            x += glyph.width().max(1) as u16;
        }
        frame.row = CString::new(row).ok()?;
        Some(frame.row.as_ptr())
    })
}

static ACTIVE: AtomicBool = AtomicBool::new(false);

struct Session {
    raw: bool,
    screen: bool,
}

impl Drop for Session {
    fn drop(&mut self) {
        if self.screen {
            let _ = execute!(io::stdout(), ResetColor, Show, LeaveAlternateScreen);
        }
        if self.raw {
            let _ = terminal::disable_raw_mode();
        }
        ACTIVE.store(false, Ordering::Release);
    }
}

pub struct Display {
    terminal: Terminal<CrosstermBackend<Stdout>>,
    key: CString,
    _session: Session,
}

#[no_mangle]
pub extern "C" fn xl_tui_open() -> *mut Display {
    guarded(ptr::null_mut(), || {
        if !io::stdin().is_terminal() || !io::stdout().is_terminal() ||
            ACTIVE.compare_exchange(false, true, Ordering::AcqRel, Ordering::Acquire).is_err() {
            return None;
        }
        // Roll back partial initialization as well as normal close.
        let mut session = Session { raw: false, screen: false };
        if !terminal::is_raw_mode_enabled().ok()? {
            terminal::enable_raw_mode().ok()?;
            session.raw = true;
        }
        session.screen = true;
        execute!(io::stdout(), EnterAlternateScreen, Hide).ok()?;
        let terminal = Terminal::new(CrosstermBackend::new(io::stdout())).ok()?;
        Some(Box::into_raw(Box::new(Display { terminal, key: CString::default(), _session: session })))
    })
}

#[no_mangle]
pub unsafe extern "C" fn xl_tui_close(display: *mut Display) {
    if !display.is_null() {
        drop(Box::from_raw(display));
    }
}

#[no_mangle]
pub unsafe extern "C" fn xl_tui_size(display: *mut Display) -> i32 {
    guarded(0, || {
        let size = display.as_ref()?.terminal.size().ok()?;
        if size.width == 0 || size.height == 0 || size.width > 512 || size.height > 256 ||
            u32::from(size.width) * u32::from(size.height) > 65535 {
            return None;
        }
        Some(i32::from(size.width) + (i32::from(size.height) << 16))
    })
}

#[no_mangle]
pub unsafe extern "C" fn xl_tui_present(display: *mut Display, canvas: *const Canvas) -> i32 {
    guarded(-1, || {
        let terminal = &mut display.as_mut()?.terminal;
        let cells = &canvas.as_ref()?.cells;
        let size = terminal.size().ok()?;
        if size.width != cells.area.width || size.height != cells.area.height {
            return Some(0);
        }
        let mut drawn = false;
        terminal.draw(|f| {
            if f.area() == cells.area {
                f.buffer_mut().clone_from(cells);
                drawn = true;
            }
        }).ok()?;
        Some(i32::from(drawn))
    })
}

fn key(timeout: Duration) -> io::Result<String> {
    let start = Instant::now();
    loop {
        if !event::poll(timeout.saturating_sub(start.elapsed()))? {
            return Ok("timeout".into());
        }
        match event::read()? {
            Event::Resize(_, _) => return Ok("resize".into()),
            Event::Key(k) if k.kind != KeyEventKind::Release => {
                let name = match k.code {
                    KeyCode::Char('c') if k.modifiers.contains(KeyModifiers::CONTROL) => "ctrl+c",
                    KeyCode::Char(ch) if !ch.is_control() => return Ok(ch.to_string()),
                    KeyCode::Up => "up",
                    KeyCode::Down => "down",
                    KeyCode::Left => "left",
                    KeyCode::Right => "right",
                    KeyCode::Esc => "esc",
                    KeyCode::Enter => "enter",
                    KeyCode::Backspace => "backspace",
                    KeyCode::Tab => "tab",
                    KeyCode::Home => "home",
                    KeyCode::End => "end",
                    KeyCode::PageUp => "pageup",
                    KeyCode::PageDown => "pagedown",
                    _ => "other",
                };
                return Ok(name.into());
            }
            _ => {}
        }
        if start.elapsed() >= timeout {
            return Ok("timeout".into());
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn xl_tui_read(display: *mut Display, timeout_ms: i32) -> *const c_char {
    guarded(c"".as_ptr(), || {
        let display = display.as_mut()?;
        let timeout = Duration::from_millis(u64::try_from(timeout_ms).ok()?);
        display.key = CString::new(key(timeout).ok()?).ok()?;
        Some(display.key.as_ptr())
    })
}
