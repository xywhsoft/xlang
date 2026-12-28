//! Length-delimited C ABI. Handles have one owner and are used sequentially.
//! Returned views borrow the handle or result until copied by xlang.
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::{ptr, slice, str};
use tokenizers::{
    EncodeInput, Encoding, PaddingDirection, PaddingParams, PaddingStrategy, PostProcessor, Tokenizer,
    TruncationDirection, TruncationParams, TruncationStrategy,
};

#[repr(C)]
pub struct View {
    data: *const u8,
    size: usize,
}

fn view(s: &str) -> View {
    View { data: s.as_ptr(), size: s.len() }
}

unsafe fn text<'a>(data: *const u8, size: usize) -> Result<&'a str, String> {
    if size == 0 {
        return Ok("");
    }
    if data.is_null() || size > isize::MAX as usize {
        return Err("Invalid text buffer".into());
    }
    str::from_utf8(slice::from_raw_parts(data, size)).map_err(|e| e.to_string())
}

pub struct Model {
    tokenizer: Option<Tokenizer>,
    full_size: usize,
    message: String,
}

struct Window {
    data: Encoding,
    sequences: Vec<Option<usize>>,
}

pub struct Output(Vec<Window>);

fn guarded<T>(op: impl FnOnce() -> Result<T, String>) -> Result<T, String> {
    catch_unwind(AssertUnwindSafe(op))
        .unwrap_or_else(|_| Err("Tokenizer rejected the input or configuration".into()))
}

impl Model {
    fn apply<T>(&mut self, failure: T, op: impl FnOnce(&mut Tokenizer) -> Result<T, String>) -> T {
        let Some(tokenizer) = &mut self.tokenizer else { return failure };
        match guarded(|| op(tokenizer)) {
            Ok(value) => value,
            Err(reason) => {
                self.message = reason;
                failure
            }
        }
    }

    fn output(&mut self, op: impl FnOnce(&mut Tokenizer) -> Result<String, String>) -> i32 {
        if let Some(s) = self.apply(None, |t| op(t).map(Some)) {
            self.message = s;
            1
        } else {
            0
        }
    }
}

fn check_limit(t: &Tokenizer, limit: &TruncationParams, pair: bool, special: bool) -> Result<(), String> {
    let added = if special { t.get_post_processor().map_or(0, |p| p.added_tokens(pair)) } else { 0 };
    if limit.max_length <= added || limit.stride >= limit.max_length - added {
        return Err("Window must leave room for input after special tokens and stride".into());
    }
    Ok(())
}

#[no_mangle]
pub unsafe extern "C" fn xl_tok_load(data: *const u8, size: usize) -> *mut Model {
    // A JIT host may unload the DLL immediately after the last call. Do not
    // leave a global Rayon worker pool running inside the library on unload.
    tokenizers::parallelism::set_parallelism(false);
    let loaded = guarded(|| {
        let t = Tokenizer::from_bytes(text(data, size)?.as_bytes()).map_err(|e| e.to_string())?;
        // Upstream merges and clones the entire vocabulary for this count.
        // Padding and truncation never change the vocabulary.
        let full_size = t.get_vocab_size(true);
        if full_size == 0 {
            return Err("Empty tokenizer vocabulary".into());
        }
        if let Some(limit) = t.get_truncation() {
            check_limit(&t, limit, false, true)?;
        }
        Ok((t, full_size))
    });
    let owner = match loaded {
        Ok((t, full_size)) => Model { tokenizer: Some(t), full_size, message: String::new() },
        Err(message) => Model { tokenizer: None, full_size: 0, message },
    };
    Box::into_raw(Box::new(owner))
}

#[no_mangle]
pub extern "C" fn xl_tok_ready(m: &Model) -> i32 {
    m.tokenizer.is_some() as i32
}

#[no_mangle]
pub unsafe extern "C" fn xl_tok_close(m: *mut Model) {
    if !m.is_null() {
        drop(Box::from_raw(m));
    }
}

#[no_mangle]
pub extern "C" fn xl_tok_text(m: &Model) -> View {
    view(&m.message)
}

#[no_mangle]
pub extern "C" fn xl_tok_size(m: &mut Model, added: i32) -> i64 {
    if added != 0 {
        return m.full_size as i64;
    }
    m.apply(-1, |t| Ok(t.get_vocab_size(false) as i64))
}

#[no_mangle]
pub unsafe extern "C" fn xl_tok_lookup(m: &mut Model, p: *const u8, n: usize) -> i64 {
    m.apply(-2, |t| Ok(t.token_to_id(text(p, n)?).map_or(-1, i64::from)))
}

fn token(t: &Tokenizer, id: i64) -> Result<String, String> {
    u32::try_from(id).ok().and_then(|k| t.id_to_token(k))
        .ok_or_else(|| format!("Unknown token ID {id}"))
}

#[no_mangle]
pub extern "C" fn xl_tok_name(m: &mut Model, id: i64) -> i32 {
    m.output(|t| token(t, id))
}

#[no_mangle]
pub extern "C" fn xl_tok_json(m: &mut Model) -> i32 {
    m.output(|t| t.to_string(false).map_err(|e| e.to_string()))
}

#[no_mangle]
pub extern "C" fn xl_tok_truncate(m: &mut Model, length: i32, stride: i32, strategy: i32, left: i32) -> i32 {
    m.apply(0, |t| {
        let params = if length == 0 {
            None
        } else {
            let limit = TruncationParams {
                max_length: usize::try_from(length).map_err(|e| e.to_string())?,
                stride: usize::try_from(stride).map_err(|e| e.to_string())?,
                direction: if left == 0 { TruncationDirection::Right } else { TruncationDirection::Left },
                strategy: match strategy {
                    0 => TruncationStrategy::LongestFirst,
                    1 => TruncationStrategy::OnlyFirst,
                    2 => TruncationStrategy::OnlySecond,
                    _ => return Err("Invalid truncation strategy".into()),
                },
            };
            check_limit(t, &limit, false, true)?;
            Some(limit)
        };
        t.with_truncation(params).map_err(|e| e.to_string())?;
        Ok(1)
    })
}

#[no_mangle]
pub extern "C" fn xl_tok_pad(m: &mut Model, length: i32, id: i64, left: i32, type_id: i32) -> i32 {
    padding(m, length, id, left, type_id, 0)
}

#[no_mangle]
pub extern "C" fn xl_tok_batch_pad(m: &mut Model, id: i64, left: i32, type_id: i32, multiple: i32) -> i32 {
    padding(m, -1, id, left, type_id, multiple)
}

fn padding(m: &mut Model, length: i32, id: i64, left: i32, type_id: i32, multiple: i32) -> i32 {
    m.apply(0, |t| {
        let params = if length == 0 {
            None
        } else {
            let strategy = if length == -1 {
                PaddingStrategy::BatchLongest
            } else {
                PaddingStrategy::Fixed(usize::try_from(length).map_err(|e| e.to_string())?)
            };
            Some(PaddingParams {
                strategy,
                direction: if left == 0 { PaddingDirection::Right } else { PaddingDirection::Left },
                pad_to_multiple_of: match multiple {
                    0 => None,
                    1..=4096 => Some(multiple as usize),
                    _ => return Err("Invalid padding multiple".into()),
                },
                pad_token: token(t, id)?,
                pad_id: id as u32,
                pad_type_id: u32::try_from(type_id).map_err(|e| e.to_string())?,
            })
        };
        t.with_padding(params);
        Ok(1)
    })
}

#[no_mangle]
pub unsafe extern "C" fn xl_tok_encode(
    m: &mut Model, a: *const u8, n: usize, b: *const u8, len: usize, pair: i32, special: i32,
) -> *mut Output {
    m.apply(ptr::null_mut(), |t| {
        let first = text(a, n)?;
        if let Some(limit) = t.get_truncation() {
            check_limit(t, limit, pair != 0, special != 0)?;
        }
        let data = if pair == 0 {
            t.encode(first, special != 0)
        } else {
            t.encode((first, text(b, len)?), special != 0)
        }.map_err(|e| e.to_string())?;
        Ok(Box::into_raw(Box::new(collect_windows(data)?)))
    })
}

fn collect_windows(mut data: Encoding) -> Result<Output, String> {
    let rest = data.take_overflowing();
    if rest.len() >= i32::MAX as usize {
        return Err("Too many overflow windows".into());
    }
    let mut windows = Vec::with_capacity(rest.len() + 1);
    for data in std::iter::once(data).chain(rest) {
        if data.len() > i32::MAX as usize {
            return Err("Token count exceeds the array limit".into());
        }
        let sequences = data.get_sequence_ids();
        windows.push(Window { data, sequences });
    }
    Ok(Output(windows))
}

#[repr(C)]
pub struct Input {
    first: View,
    second: View,
}

pub struct Batch(Vec<Output>);

#[no_mangle]
pub unsafe extern "C" fn xl_tok_batch(
    m: &mut Model, items: *const Input, count: i32, pair: i32, special: i32,
) -> *mut Batch {
    m.apply(ptr::null_mut(), |t| {
        if items.is_null() || !(1..=4096).contains(&count) {
            return Err("Invalid tokenizer batch size".into());
        }
        if let Some(limit) = t.get_truncation() {
            check_limit(t, limit, pair != 0, special != 0)?;
        }
        let rows = slice::from_raw_parts(items, count as usize);
        let mut inputs: Vec<EncodeInput> = Vec::with_capacity(rows.len());
        for item in rows {
            let first = text(item.first.data, item.first.size)?;
            inputs.push(if pair == 0 {
                first.into()
            } else {
                (first, text(item.second.data, item.second.size)?).into()
            });
        }
        // Keep each overflow group attached to its source row. The upstream
        // batch call pads the rows together when BatchLongest is enabled.
        let encoded = t.encode_batch(inputs, special != 0).map_err(|e| e.to_string())?;
        let outputs = encoded.into_iter().map(collect_windows).collect::<Result<Vec<_>, _>>()?;
        Ok(Box::into_raw(Box::new(Batch(outputs))))
    })
}

#[no_mangle]
pub extern "C" fn xl_tok_batch_item(batch: &mut Batch, index: i32) -> *mut Output {
    batch.0.get_mut(index as usize).map_or(ptr::null_mut(), |item| item as *mut Output)
}

#[no_mangle]
pub unsafe extern "C" fn xl_tok_batch_free(batch: *mut Batch) {
    if !batch.is_null() {
        drop(Box::from_raw(batch));
    }
}

#[no_mangle]
pub unsafe extern "C" fn xl_tok_decode(m: &mut Model, p: *const usize, count: i32, skip: i32) -> i32 {
    m.output(|t| {
        if count < 0 || (count != 0 && p.is_null()) {
            return Err("Invalid ID buffer".into());
        }
        let ids = if count == 0 { &[] } else { slice::from_raw_parts(p, count as usize) };
        let mut checked = Vec::with_capacity(ids.len());
        for &id in ids {
            // Upstream silently filters IDs absent from the vocabulary.
            token(t, id as i64)?;
            checked.push(id as u32);
        }
        t.decode(&checked, skip != 0).map_err(|e| e.to_string())
    })
}

#[no_mangle]
pub extern "C" fn xl_tok_windows(result: &Output) -> i32 {
    result.0.len() as i32
}

#[no_mangle]
pub extern "C" fn xl_tok_length(result: &Output, window: i32) -> i32 {
    result.0.get(window as usize).map_or(-1, |w| w.data.len() as i32)
}

#[no_mangle]
pub extern "C" fn xl_tok_field(result: &Output, window: i32, index: i32, field: i32) -> i64 {
    let Some(w) = result.0.get(window as usize) else { return -1 };
    let i = index as usize;
    let data = &w.data;
    match field {
        0 => data.get_ids().get(i).map(|&v| i64::from(v)),
        1 => data.get_type_ids().get(i).map(|&v| i64::from(v)),
        2 => data.get_attention_mask().get(i).map(|&v| i64::from(v)),
        3 => data.get_special_tokens_mask().get(i).map(|&v| i64::from(v)),
        4 => data.get_offsets().get(i).map(|v| v.0 as i64),
        5 => data.get_offsets().get(i).map(|v| v.1 as i64),
        6 => data.get_word_ids().get(i).copied().flatten().map(i64::from),
        7 => w.sequences.get(i).copied().flatten().map(|v| v as i64),
        _ => None,
    }.unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn xl_tok_token(result: &Output, window: i32, index: i32) -> View {
    result.0.get(window as usize)
        .and_then(|w| w.data.get_tokens().get(index as usize))
        .map_or_else(|| view(""), |t| view(t))
}

#[no_mangle]
pub unsafe extern "C" fn xl_tok_free(result: *mut Output) {
    if !result.is_null() {
        drop(Box::from_raw(result));
    }
}
