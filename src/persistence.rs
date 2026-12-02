use std::fs;
use std::path::{Path, PathBuf};

use chrono::Local;

use crate::models::{EditableForm, PersistedAppState, TraverseProject};

pub fn resolve_storage_dir(android_dir: Option<&PathBuf>) -> PathBuf {
    if let Some(dir) = android_dir {
        let _ = fs::create_dir_all(dir);
        return dir.clone();
    }

    #[cfg(target_os = "windows")]
    let base = std::env::var_os("APPDATA")
        .map(PathBuf::from)
        .unwrap_or_else(std::env::temp_dir);

    #[cfg(target_os = "macos")]
    let base = std::env::var_os("HOME")
        .map(|h| PathBuf::from(h).join("Library/Application Support"))
        .unwrap_or_else(std::env::temp_dir);

    #[cfg(not(any(target_os = "windows", target_os = "macos")))]
    let base = std::env::var_os("XDG_DATA_HOME")
        .map(PathBuf::from)
        .or_else(|| std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".local/share")))
        .unwrap_or_else(std::env::temp_dir);

    let dir = base.join("traverse_calculator");
    let _ = fs::create_dir_all(&dir);
    dir
}

pub fn state_file_path(storage_dir: &Path) -> PathBuf {
    storage_dir.join("app_state.json")
}

pub fn load_state(storage_dir: &Path) -> PersistedAppState {
    let path = state_file_path(storage_dir);
    if let Ok(raw) = fs::read_to_string(&path) {
        if let Ok(mut parsed) = serde_json::from_str::<PersistedAppState>(&raw) {
            if parsed.projects.is_empty() {
                parsed = PersistedAppState::default();
            }
            if !parsed
                .projects
                .iter()
                .any(|p| p.id == parsed.active_project_id)
            {
                parsed.active_project_id = parsed.projects[0].id.clone();
            }
            return parsed;
        }
    }
    PersistedAppState::default()
}

pub fn save_state(storage_dir: &Path, state: &PersistedAppState) -> Result<(), String> {
    let _ = fs::create_dir_all(storage_dir);
    let path = state_file_path(storage_dir);
    let tmp = storage_dir.join("app_state.json.tmp");
    let json = serde_json::to_string_pretty(state).map_err(|e| e.to_string())?;
    fs::write(&tmp, json.as_bytes()).map_err(|e| e.to_string())?;
    fs::rename(&tmp, &path).or_else(|_| fs::write(&path, json.as_bytes())).map_err(|e| e.to_string())?;
    Ok(())
}

pub fn now_timestamp() -> String {
    Local::now().format("%Y-%m-%d %H:%M:%S").to_string()
}

pub fn unique_id(prefix: &str) -> String {
    let ms = Local::now().timestamp_millis();
    format!("{prefix}-{ms}")
}

#[derive(Debug, Clone, PartialEq)]
pub struct UndoSnapshot {
    pub project: TraverseProject,
    pub form: EditableForm,
}

#[derive(Debug, Default)]
pub struct UndoRedoStack {
    undo: Vec<UndoSnapshot>,
    redo: Vec<UndoSnapshot>,
}

impl UndoRedoStack {
    pub fn record(&mut self, prev: UndoSnapshot) {
        if self.undo.last() == Some(&prev) {
            return;
        }
        self.undo.push(prev);
        if self.undo.len() > 80 {
            self.undo.remove(0);
        }
        self.redo.clear();
    }

    pub fn undo(&mut self, current: UndoSnapshot) -> Option<UndoSnapshot> {
        let prev = self.undo.pop()?;
        self.redo.push(current);
        Some(prev)
    }

    pub fn redo(&mut self, current: UndoSnapshot) -> Option<UndoSnapshot> {
        let next = self.redo.pop()?;
        self.undo.push(current);
        Some(next)
    }

    pub fn can_undo(&self) -> bool {
        !self.undo.is_empty()
    }

    pub fn can_redo(&self) -> bool {
        !self.redo.is_empty()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn state_persists_and_restores_across_restarts() {
        let dir = std::env::temp_dir().join(format!("trav_test_{}", Local::now().timestamp_nanos_opt().unwrap_or(1)));
        let mut st = PersistedAppState::default();
        st.dark_mode = true;
        st.active_tab_idx = 3;
        st.scroll_offset_y = 145.5;
        save_state(&dir, &st).unwrap();
        let loaded = load_state(&dir);
        assert!(loaded.dark_mode);
        assert_eq!(loaded.active_tab_idx, 3);
        assert!((loaded.scroll_offset_y - 145.5).abs() < 1e-4);
        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn undo_redo_round_trip() {
        let mut stack = UndoRedoStack::default();
        let p1 = TraverseProject::create_sample();
        let mut p2 = p1.clone();
        p2.project_name = "Edited".into();
        let f = EditableForm::default();
        stack.record(UndoSnapshot { project: p1.clone(), form: f.clone() });
        let restored = stack.undo(UndoSnapshot { project: p2.clone(), form: f.clone() }).unwrap();
        assert_eq!(restored.project.project_name, p1.project_name);
        let redone = stack.redo(restored).unwrap();
        assert_eq!(redone.project.project_name, "Edited");
    }
}
