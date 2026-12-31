//! Embedded build-time schema catalog and bounded paging for `OP_SCHEMA` (`0x0002`).
//!
//! `schema.json` is generated on native ARM64 by `schemagen` from upstream PhotoCraft `0.24.6`
//! (`command_specs()`, `param_schema::of()`, `GalleryFilter::ALL`) and staged beside this file
//! before `cargo build`. Every reply strictly fits inside `SH_MAX_STREAM_RESP_BYTES = 65536`.

use std::sync::OnceLock;

use serde::Deserialize;
use serde_json::{Value, json};

use crate::engine::{ERR_BAD_ARG, ERR_TOO_SMALL};

const SCHEMA_JSON: &str = include_str!("schema.json");
const MAX_SCHEMA_PAGE_LIMIT: usize = 64;
const DEFAULT_SCHEMA_PAGE_LIMIT: usize = 16;

static SCHEMA_CACHE: OnceLock<Option<Value>> = OnceLock::new();

#[derive(Deserialize)]
struct SchemaReq {
    #[serde(default = "default_section")]
    section: String,
    #[serde(default)]
    category: Option<String>,
    #[serde(default)]
    id: Option<String>,
    #[serde(default)]
    offset: usize,
    #[serde(default = "default_limit")]
    limit: usize,
}

fn default_section() -> String {
    "summary".to_string()
}

fn default_limit() -> usize {
    DEFAULT_SCHEMA_PAGE_LIMIT
}

pub(crate) fn load_root() -> Option<&'static Value> {
    SCHEMA_CACHE
        .get_or_init(|| serde_json::from_str(SCHEMA_JSON).ok())
        .as_ref()
}

pub fn handle_op_schema(req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
    let parsed: SchemaReq = if req.is_empty() {
        SchemaReq {
            section: default_section(),
            category: None,
            id: None,
            offset: 0,
            limit: DEFAULT_SCHEMA_PAGE_LIMIT,
        }
    } else {
        serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?
    };
    let root = load_root().ok_or(ERR_BAD_ARG)?;
    let limit = parsed.limit.clamp(1, MAX_SCHEMA_PAGE_LIMIT);

    let payload = match parsed.section.as_str() {
        "summary" => json!({
            "version": root.get("version").cloned().unwrap_or(Value::Null),
            "counts": root.get("counts").cloned().unwrap_or(Value::Null),
            "categories": root.get("categories").cloned().unwrap_or(Value::Null),
            "menus": root.get("menus").cloned().unwrap_or(Value::Null),
            "tools": root.get("tools").cloned().unwrap_or(Value::Null),
        }),
        "menus" => json!({
            "menus": root.get("menus").cloned().unwrap_or(json!([])),
        }),
        "tools" => json!({
            "tools": root.get("tools").cloned().unwrap_or(json!([])),
        }),
        "command" => {
            let want = parsed.id.as_deref().ok_or(ERR_BAD_ARG)?;
            let cmds = root.get("commands").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
            cmds.iter()
                .find(|c| c.get("id").and_then(Value::as_str) == Some(want))
                .cloned()
                .ok_or(ERR_BAD_ARG)?
        }
        "commands" => {
            let cmds = root.get("commands").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
            let filtered: Vec<&Value> = cmds
                .iter()
                .filter(|c| match parsed.category.as_deref() {
                    Some(cat) => c.get("category").and_then(Value::as_str) == Some(cat),
                    None => true,
                })
                .collect();
            let total = filtered.len();
            let start = parsed.offset.min(total);
            let mut count = limit.min(total - start);
            loop {
                let slice: Vec<Value> = filtered[start..start + count].iter().map(|v| (*v).clone()).collect();
                let candidate = json!({
                    "total": total,
                    "offset": start,
                    "limit": count,
                    "next_offset": if start + count < total { Some(start + count) } else { None::<usize> },
                    "commands": slice,
                });
                let bytes = serde_json::to_vec(&candidate).map_err(|_| ERR_BAD_ARG)?;
                if bytes.len() <= resp_cap {
                    return Ok(bytes);
                }
                if count <= 1 {
                    return Err(ERR_TOO_SMALL);
                }
                count /= 2;
            }
        }
        _ => return Err(ERR_BAD_ARG),
    };

    let bytes = serde_json::to_vec(&payload).map_err(|_| ERR_BAD_ARG)?;
    if bytes.len() > resp_cap {
        return Err(ERR_TOO_SMALL);
    }
    Ok(bytes)
}
