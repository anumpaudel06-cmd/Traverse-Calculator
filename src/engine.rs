use std::collections::HashSet;

use crate::models::{
    AdjustmentMethod, AngleInputMode, AngleType, AppVersion, DistanceUnit, ObsDirection,
    SecondsPrecision, SelfCheckItem, SelfCheckStatus, StationResult, TraverseDirection,
    TraverseProject, TraverseResult, TraverseType,
};

pub fn normalize_bearing(deg: f64) -> f64 {
    let mut r = deg % 360.0;
    if r < 0.0 {
        r += 360.0;
    }
    if r >= 360.0 || (r - 360.0).abs() < 1e-12 {
        r = 0.0;
    }
    r
}

pub fn shortest_angular_diff(a: f64, b: f64) -> f64 {
    let mut diff = normalize_bearing(a) - normalize_bearing(b);
    if diff > 180.0 {
        diff -= 360.0;
    }
    if diff < -180.0 {
        diff += 360.0;
    }
    diff
}

pub fn decompose_dms(decimal_deg: f64, wrap_360: bool) -> (i32, i32, i32, f64) {
    let mut sign = 1;
    let mut val = decimal_deg;
    if wrap_360 {
        val = normalize_bearing(val);
    } else if val < 0.0 {
        sign = -1;
        val = -val;
    }

    let mut total_centisec = (val * 360000.0).round() as i64;
    if wrap_360 {
        const FULL_CIRCLE_CS: i64 = 360 * 360000;
        total_centisec = ((total_centisec % FULL_CIRCLE_CS) + FULL_CIRCLE_CS) % FULL_CIRCLE_CS;
    }

    let d = (total_centisec / 360000) as i32;
    let rem = total_centisec % 360000;
    let m = (rem / 6000) as i32;
    let s = (rem % 6000) as f64 / 100.0;
    (sign, d, m, s)
}

pub fn format_dms(decimal_deg: f64, wrap_360: bool, deflection_mode: bool) -> String {
    let (sign, d, m, s) = decompose_dms(decimal_deg, wrap_360);
    if deflection_mode {
        let dir_tag = if sign >= 0 { " R" } else { " L" };
        format!("{d}\u{00B0} {m:02}' {s:05.2}\"{dir_tag}")
    } else if wrap_360 {
        format!("{d:03}\u{00B0} {m:02}' {s:05.2}\"")
    } else {
        let prefix = if sign < 0 { "-" } else { "" };
        format!("{prefix}{d}\u{00B0} {m:02}' {s:05.2}\"")
    }
}

pub fn format_dms_whole(decimal_deg: f64, wrap_360: bool, deflection_mode: bool) -> String {
    let mut sign = 1;
    let mut val = decimal_deg;
    if wrap_360 {
        val = normalize_bearing(val);
    } else if val < 0.0 {
        sign = -1;
        val = -val;
    }
    let mut total_sec = (val * 3600.0).round() as i64;
    if wrap_360 {
        const FULL: i64 = 360 * 3600;
        total_sec = ((total_sec % FULL) + FULL) % FULL;
    }
    let d = total_sec / 3600;
    let rem = total_sec % 3600;
    let m = rem / 60;
    let s = rem % 60;
    if deflection_mode {
        let dir_tag = if sign >= 0 { " R" } else { " L" };
        format!("{d}\u{00B0} {m:02}' {s:02}\"{dir_tag}")
    } else if wrap_360 {
        format!("{d:03}\u{00B0} {m:02}' {s:02}\"")
    } else {
        let prefix = if sign < 0 { "-" } else { "" };
        format!("{prefix}{d}\u{00B0} {m:02}' {s:02}\"")
    }
}

pub fn format_quadrantal_bearing(wcb_deg: f64) -> String {
    let b = normalize_bearing(wcb_deg);
    let (ns, ew, angle) = if b < 90.0 {
        ("N", "E", b)
    } else if b < 180.0 {
        ("S", "E", 180.0 - b)
    } else if b < 270.0 {
        ("S", "W", b - 180.0)
    } else {
        ("N", "W", 360.0 - b)
    };
    let (_, d, m, s) = decompose_dms(angle, false);
    format!("{ns} {d:02}\u{00B0} {m:02}' {s:05.2}\" {ew}")
}

/// Parses DMS text ("97°39'25\"", "97 39 25", "97d39m25.5s"), decimal degrees ("97.6569"),
/// or quadrantal bearings ("N 72°15'20\" E", "S45°30'W").
pub fn parse_flexible_angle_text(raw: &str) -> Result<f64, String> {
    let s = raw.trim();
    if s.is_empty() {
        return Err("Angle input is empty.".into());
    }

    let upper = s.to_ascii_uppercase();
    // Check quadrantal format: starts with N or S and ends with E or W
    if (upper.starts_with('N') || upper.starts_with('S'))
        && (upper.ends_with('E') || upper.ends_with('W'))
        && upper.len() >= 3
    {
        let ns = upper.chars().next().unwrap();
        let ew = upper.chars().last().unwrap();
        let inner = s[1..s.len() - 1].trim();
        let inner_deg = parse_numeric_or_dms(inner)?.abs();
        if inner_deg > 90.0 + 1e-9 {
            return Err("Quadrantal bearing angle must be between 0° and 90°.".into());
        }
        let wcb = match (ns, ew) {
            ('N', 'E') => inner_deg,
            ('S', 'E') => 180.0 - inner_deg,
            ('S', 'W') => 180.0 + inner_deg,
            ('N', 'W') => 360.0 - inner_deg,
            _ => return Err("Invalid quadrantal bearing format.".into()),
        };
        return Ok(normalize_bearing(wcb));
    }

    parse_numeric_or_dms(s)
}

fn parse_numeric_or_dms(raw: &str) -> Result<f64, String> {
    let s = raw.trim();
    if let Ok(v) = s.parse::<f64>() {
        if v.is_finite() {
            return Ok(v);
        }
    }

    let mut sign = 1.0;
    let mut work = s;
    if let Some(rest) = work.strip_prefix('-') {
        sign = -1.0;
        work = rest.trim();
    } else if let Some(rest) = work.strip_prefix('+') {
        work = rest.trim();
    }

    // Check trailing R / L deflection suffix
    if work.to_ascii_uppercase().ends_with(" L") || work.to_ascii_uppercase().ends_with("L") {
        if !work.chars().last().unwrap().is_ascii_digit() {
            sign = -1.0;
            work = work[..work.len() - 1].trim();
        }
    } else if work.to_ascii_uppercase().ends_with(" R") || work.to_ascii_uppercase().ends_with("R")
    {
        if !work.chars().last().unwrap().is_ascii_digit() {
            sign = 1.0;
            work = work[..work.len() - 1].trim();
        }
    }

    let cleaned: String = work
        .chars()
        .map(|c| match c {
            '°' | 'º' | 'd' | 'D' | '\'' | '’' | 'm' | 'M' | '"' | '”' | 's' | 'S' | ':' | ',' => ' ',
            _ => c,
        })
        .collect();
    let parts: Vec<&str> = cleaned.split_whitespace().collect();
    if parts.is_empty() || parts.len() > 3 {
        return Err(format!("Could not parse angle '{raw}'. Use DMS (e.g. 97°39'25\") or decimal degrees."));
    }

    let d: f64 = parts[0]
        .parse()
        .map_err(|_| format!("Invalid degrees in angle '{raw}'."))?;
    let m: f64 = if parts.len() >= 2 {
        parts[1]
            .parse()
            .map_err(|_| format!("Invalid minutes in angle '{raw}'."))?
    } else {
        0.0
    };
    let sec: f64 = if parts.len() == 3 {
        parts[2]
            .parse()
            .map_err(|_| format!("Invalid seconds in angle '{raw}'."))?
    } else {
        0.0
    };

    if !d.is_finite() || !m.is_finite() || !sec.is_finite() || m < 0.0 || m >= 60.0 || sec < 0.0 || sec >= 60.0 {
        return Err(format!("Minutes (0-59) and seconds (0-<60) out of range in '{raw}'."));
    }

    let mag = d.abs() + m / 60.0 + sec / 3600.0;
    let total_sign = if d < 0.0 { -1.0 } else { sign };
    Ok(total_sign * mag)
}

#[derive(Debug, Clone)]
pub struct BearingConversion {
    pub wcb_deg: f64,
    pub wcb_dms: String,
    pub azimuth_deg: f64,
    pub azimuth_dms: String,
    pub quadrantal: String,
    pub decimal_deg: f64,
}

pub fn convert_bearing(input: &str) -> Result<BearingConversion, String> {
    let deg = parse_flexible_angle_text(input)?;
    let wcb = normalize_bearing(deg);
    Ok(BearingConversion {
        wcb_deg: wcb,
        wcb_dms: format_dms(wcb, true, false),
        azimuth_deg: wcb,
        azimuth_dms: format_dms(wcb, true, false),
        quadrantal: format_quadrantal_bearing(wcb),
        decimal_deg: wcb,
    })
}

/// Distributes `total_whole_sec` across `n` angles as evenly as possible using
/// largest-remainder / first-come distribution so the sum equals `total_whole_sec` EXACTLY.
pub fn distribute_whole_seconds(total_whole_sec: i64, n: usize) -> Vec<i64> {
    if n == 0 {
        return Vec::new();
    }
    let sign = if total_whole_sec < 0 { -1i64 } else { 1i64 };
    let abs_total = total_whole_sec.abs();
    let n_i64 = n as i64;
    let base = abs_total / n_i64;
    let rem = (abs_total % n_i64) as usize;
    (0..n)
        .map(|i| {
            let extra = if i < rem { 1 } else { 0 };
            sign * (base + extra)
        })
        .collect()
}

fn controlled_balance_rounding(
    raw_values: &[f64],
    distances: &[f64],
    decimals: usize,
) -> (Vec<f64>, Vec<f64>, Vec<i64>) {
    let n = raw_values.len();
    let scale = 10f64.powi(decimals as i32);
    let unit = 1.0 / scale;

    let mut disp = vec![0.0; n];
    let mut rounding_adj = vec![0.0; n];
    let mut ticks = vec![0i64; n];
    let mut scaled = vec![0.0; n];
    let mut sum_ticks: i64 = 0;

    for i in 0..n {
        scaled[i] = raw_values[i] * scale;
        ticks[i] = scaled[i].round() as i64;
        sum_ticks += ticks[i];
    }

    if sum_ticks != 0 {
        let mut order: Vec<usize> = (0..n).collect();
        let step: i64 = if sum_ticks > 0 { -1 } else { 1 };
        let mut remaining = sum_ticks.abs();

        while remaining > 0 {
            order.sort_by(|&a, &b| {
                let res_a = ticks[a] as f64 - scaled[a];
                let res_b = ticks[b] as f64 - scaled[b];
                if (res_a - res_b).abs() > 1e-12 {
                    if step < 0 {
                        res_b.total_cmp(&res_a)
                    } else {
                        res_a.total_cmp(&res_b)
                    }
                } else {
                    distances[b].total_cmp(&distances[a])
                }
            });

            let batch = (remaining as usize).min(n);
            for &idx in order.iter().take(batch) {
                ticks[idx] += step;
                rounding_adj[idx] += step as f64 * unit;
                remaining -= 1;
            }
        }
    }

    for i in 0..n {
        disp[i] = ticks[i] as f64 / scale;
        if disp[i].abs() < 0.5 * unit {
            disp[i] = 0.0;
        }
        if rounding_adj[i].abs() < 0.5 * unit {
            rounding_adj[i] = 0.0;
        }
    }

    (disp, rounding_adj, ticks)
}

fn next_bearing_from_angle(
    prev_bearing: f64,
    angle_deg: f64,
    angle_type: AngleType,
    obs_direction: ObsDirection,
) -> f64 {
    if angle_type == AngleType::Deflection {
        return normalize_bearing(prev_bearing + angle_deg);
    }
    let back_bearing = prev_bearing + 180.0;
    match obs_direction {
        ObsDirection::Clockwise => normalize_bearing(back_bearing + angle_deg),
        ObsDirection::Anticlockwise => normalize_bearing(back_bearing - angle_deg),
    }
}

pub fn compute_traverse_for_version(
    project: &TraverseProject,
    version: AppVersion,
) -> Result<TraverseResult, String> {
    match version {
        AppVersion::Legacy => compute_traverse_legacy(project),
        AppVersion::New => compute_traverse_advanced(project),
    }
}

/// Backward-compatible wrapper preserved for existing callers & tests.
pub fn compute_traverse(project: &TraverseProject) -> Result<TraverseResult, String> {
    compute_traverse_legacy(project)
}

/// Exact Legacy computation engine — preserves 100% of original behavior, validation, and outputs.
pub fn compute_traverse_legacy(project: &TraverseProject) -> Result<TraverseResult, String> {
    let n = project.stations.len();
    if n < 3 {
        return Err("A closed traverse requires at least 3 stations.".into());
    }

    if project.decimal_places < 3 || project.decimal_places > 6 {
        return Err("Display precision must be between 3 and 6 decimal places.".into());
    }

    let init_b_deg: i32 = project
        .init_bearing_deg
        .trim()
        .parse()
        .map_err(|_| "Initial Bearing Degrees, Minutes, and Seconds are required and must be valid numbers.")?;
    let init_b_min: i32 = project
        .init_bearing_min
        .trim()
        .parse()
        .map_err(|_| "Initial Bearing Degrees, Minutes, and Seconds are required and must be valid numbers.")?;
    let init_b_sec: f64 = project
        .init_bearing_sec
        .trim()
        .parse()
        .map_err(|_| "Initial Bearing Degrees, Minutes, and Seconds are required and must be valid numbers.")?;

    if !(0..360).contains(&init_b_deg)
        || !(0..60).contains(&init_b_min)
        || !init_b_sec.is_finite()
        || !(0.0..60.0).contains(&init_b_sec)
    {
        return Err(
            "Invalid initial bearing DMS (Degrees 0-359, Minutes 0-59, Seconds 0-<60).".into(),
        );
    }

    let init_easting: f64 = project
        .init_easting
        .trim()
        .parse()
        .map_err(|_| "Initial Easting and Initial Northing are required numeric values.")?;
    let init_northing: f64 = project
        .init_northing
        .trim()
        .parse()
        .map_err(|_| "Initial Easting and Initial Northing are required numeric values.")?;

    if !init_easting.is_finite() {
        return Err("Missing or invalid initial Easting.".into());
    }
    if !init_northing.is_finite() {
        return Err("Missing or invalid initial Northing.".into());
    }

    let init_elevation: Option<f64> = if project.init_elevation.trim().is_empty() {
        None
    } else {
        let z: f64 = project
            .init_elevation
            .trim()
            .parse()
            .map_err(|_| "Initial Elevation must be a valid number or left blank.")?;
        if !z.is_finite() {
            return Err("Invalid initial Elevation value.".into());
        }
        Some(z)
    };

    let max_allow_sec = project
        .max_angular_misclosure_sec
        .trim()
        .parse::<f64>()
        .ok()
        .filter(|v| v.is_finite() && *v > 0.0)
        .unwrap_or(300.0);

    let min_rel_prec = project
        .min_relative_precision
        .trim()
        .parse::<f64>()
        .ok()
        .filter(|v| v.is_finite())
        .unwrap_or(0.0);

    let legacy_angle_type = match project.angle_type {
        AngleType::Interior | AngleType::Exterior | AngleType::Deflection => project.angle_type,
        AngleType::Bearing | AngleType::Azimuth => {
            return Err("Legacy mode supports Interior, Exterior, or Deflection angles. Switch to New / Advanced version for direct Bearing/Azimuth mode.".into());
        }
    };

    match legacy_angle_type {
        AngleType::Interior => {
            if project.traverse_direction == TraverseDirection::Clockwise
                && project.obs_direction == ObsDirection::Clockwise
            {
                return Err(
                    "Incorrect angle convention / traverse direction: For a Clockwise closed traverse, \
                    Interior angles are measured Anticlockwise from backsight to foresight (angles to the left). \
                    Change Observation Direction to Anticlockwise, or select Exterior angles / Anticlockwise traverse."
                        .into(),
                );
            }
            if project.traverse_direction == TraverseDirection::Anticlockwise
                && project.obs_direction == ObsDirection::Anticlockwise
            {
                return Err(
                    "Incorrect angle convention / traverse direction: For an Anticlockwise closed traverse, \
                    Interior angles are measured Clockwise from backsight to foresight (angles to the right). \
                    Change Observation Direction to Clockwise, or select Exterior angles / Clockwise traverse."
                        .into(),
                );
            }
        }
        AngleType::Exterior => {
            if project.traverse_direction == TraverseDirection::Clockwise
                && project.obs_direction == ObsDirection::Anticlockwise
            {
                return Err(
                    "Incorrect angle convention / traverse direction: For a Clockwise closed traverse, \
                    Exterior angles are measured Clockwise from backsight to foresight (angles to the right)."
                        .into(),
                );
            }
            if project.traverse_direction == TraverseDirection::Anticlockwise
                && project.obs_direction == ObsDirection::Clockwise
            {
                return Err(
                    "Incorrect angle convention / traverse direction: For an Anticlockwise closed traverse, \
                    Exterior angles are measured Anticlockwise from backsight to foresight (angles to the left)."
                        .into(),
                );
            }
        }
        _ => {}
    }

    let mut stn_names = Vec::with_capacity(n);
    let mut seen_names = HashSet::new();
    let mut obs_angles = Vec::with_capacity(n);
    let mut distances = Vec::with_capacity(n);
    let mut elevations = Vec::with_capacity(n);
    let mut remarks_vec = Vec::with_capacity(n);

    for (i, st) in project.stations.iter().enumerate() {
        let name = st.station_name.trim().to_string();
        if name.is_empty() {
            return Err(format!("Missing station name at row {}.", i + 1));
        }
        let key = name.to_ascii_lowercase();
        if !seen_names.insert(key) {
            return Err(format!("Duplicate station name detected: '{name}'."));
        }
        stn_names.push(name.clone());

        let d_str = st.angle_deg.trim();
        let m_str = st.angle_min.trim();
        let s_str = st.angle_sec.trim();
        if d_str.is_empty() || m_str.is_empty() || s_str.is_empty() {
            return Err(format!("Missing horizontal angle observation at station '{name}'."));
        }
        let d: i32 = d_str.parse().map_err(|_| {
            format!("Invalid non-numeric DMS entry at station row {} ({name}).", i + 1)
        })?;
        let m: i32 = m_str.parse().map_err(|_| {
            format!("Invalid non-numeric DMS entry at station row {} ({name}).", i + 1)
        })?;
        let sec: f64 = s_str.parse().map_err(|_| {
            format!("Invalid non-numeric DMS entry at station row {} ({name}).", i + 1)
        })?;

        if !(0..60).contains(&m) || !sec.is_finite() || !(0.0..60.0).contains(&sec) {
            return Err(format!(
                "Invalid DMS minutes/seconds at station '{name}' (Minutes 0-59, Seconds 0-<60)."
            ));
        }

        let obs_angle = if legacy_angle_type == AngleType::Deflection {
            if !(0..180).contains(&d) {
                return Err(format!(
                    "Invalid deflection angle degrees at station '{name}' (must be 0 to 179)."
                ));
            }
            if st.deflection_dir != 1 && st.deflection_dir != -1 {
                return Err(format!(
                    "Invalid deflection direction at station '{name}' (must be Right/+1 or Left/-1)."
                ));
            }
            let mag = d as f64 + m as f64 / 60.0 + sec / 3600.0;
            if st.deflection_dir >= 0 {
                mag
            } else {
                -mag
            }
        } else {
            if !(0..360).contains(&d) {
                return Err(format!(
                    "Invalid horizontal angle degrees at station '{name}' (must be 0 to 359)."
                ));
            }
            let mag = d as f64 + m as f64 / 60.0 + sec / 3600.0;
            if mag <= 0.0 || mag >= 360.0 {
                return Err(format!(
                    "Horizontal angle at station '{name}' must be strictly between 0 deg and 360 deg."
                ));
            }
            mag
        };
        obs_angles.push(obs_angle);

        let dist_str = st.distance.trim();
        if dist_str.is_empty() {
            return Err(format!("Missing distance observation from station '{name}'."));
        }
        let dist: f64 = dist_str
            .parse()
            .map_err(|_| format!("Invalid non-numeric distance at station row {} ({name}).", i + 1))?;
        if !dist.is_finite() || dist <= 0.0 {
            return Err(format!(
                "Invalid distance at station '{name}': distance must be strictly positive (> 0 m)."
            ));
        }
        distances.push(dist);

        let elev_str = st.elevation.trim();
        let elev = if elev_str.is_empty() {
            None
        } else {
            let e: f64 = elev_str.parse().map_err(|_| {
                format!("Invalid non-numeric elevation at station row {} ({name}).", i + 1)
            })?;
            if !e.is_finite() {
                return Err(format!("Invalid elevation number at station '{name}'."));
            }
            Some(e)
        };
        elevations.push(elev);
        remarks_vec.push(st.remarks.trim().to_string());
    }

    let sum_obs: f64 = obs_angles.iter().sum();
    let theoretical_sum = match legacy_angle_type {
        AngleType::Interior => (n - 2) as f64 * 180.0,
        AngleType::Exterior => (n + 2) as f64 * 180.0,
        AngleType::Deflection => {
            if project.traverse_direction == TraverseDirection::Clockwise {
                360.0
            } else {
                -360.0
            }
        }
        _ => 0.0,
    };

    let angular_misclosure_deg = sum_obs - theoretical_sum;
    let angular_misclosure_sec = angular_misclosure_deg * 3600.0;

    if angular_misclosure_sec.abs() > max_allow_sec {
        let mut msg = format!(
            "Angular misclosure ({} = {:.2}\") exceeds allowable tolerance ({}\"). ",
            format_dms(angular_misclosure_deg, false, false),
            (angular_misclosure_sec * 100.0).round() / 100.0,
            max_allow_sec
        );
        if legacy_angle_type == AngleType::Interior
            && (sum_obs - (n + 2) as f64 * 180.0).abs() < 5.0
        {
            msg.push_str("Hint: Observed sum matches Exterior angles ((N+2)*180 deg).");
        } else if legacy_angle_type == AngleType::Exterior
            && (sum_obs - (n - 2) as f64 * 180.0).abs() < 5.0
        {
            msg.push_str("Hint: Observed sum matches Interior angles ((N-2)*180 deg).");
        } else if legacy_angle_type == AngleType::Deflection
            && (sum_obs + theoretical_sum).abs() < 5.0
        {
            msg.push_str("Hint: Observed deflection sum has opposite sign to selected traverse direction.");
        }
        return Err(msg);
    }

    let angle_corr_per_stn = -angular_misclosure_deg / n as f64;
    let corr_angles: Vec<f64> = obs_angles.iter().map(|a| a + angle_corr_per_stn).collect();
    let sum_corr_angles: f64 = corr_angles.iter().sum();

    let init_bearing = normalize_bearing(
        init_b_deg as f64 + init_b_min as f64 / 60.0 + init_b_sec / 3600.0,
    );

    let mut bearings = vec![0.0; n];
    bearings[0] = init_bearing;
    for i in 1..n {
        bearings[i] = next_bearing_from_angle(
            bearings[i - 1],
            corr_angles[i],
            legacy_angle_type,
            project.obs_direction,
        );
    }

    let closing_bearing_check = next_bearing_from_angle(
        bearings[n - 1],
        corr_angles[0],
        legacy_angle_type,
        project.obs_direction,
    );
    let bearing_closure_err = shortest_angular_diff(closing_bearing_check, init_bearing);
    if bearing_closure_err.abs() > 1e-7 {
        return Err(format!(
            "Bearing closure check failed! Closing bearing computed as {} vs Initial bearing {} (error = {} deg). Check angle convention.",
            format_dms(closing_bearing_check, true, false),
            format_dms(init_bearing, true, false),
            bearing_closure_err
        ));
    }

    let mut delta_e = Vec::with_capacity(n);
    let mut delta_n = Vec::with_capacity(n);
    let mut total_dist = 0.0;
    let mut sum_de = 0.0;
    let mut sum_dn = 0.0;
    let mut sum_abs_de = 0.0;
    let mut sum_abs_dn = 0.0;

    for i in 0..n {
        let rad = bearings[i].to_radians();
        let de = distances[i] * rad.sin();
        let dn = distances[i] * rad.cos();
        delta_e.push(de);
        delta_n.push(dn);
        total_dist += distances[i];
        sum_de += de;
        sum_dn += dn;
        sum_abs_de += de.abs();
        sum_abs_dn += dn.abs();
    }

    if total_dist <= 0.0 || !total_dist.is_finite() {
        return Err("Total traverse distance must be greater than zero.".into());
    }

    let linear_misclosure = sum_de.hypot(sum_dn);
    let exact_closure = linear_misclosure < 1e-12;
    let rel_prec_denom = if exact_closure {
        0.0
    } else {
        total_dist / linear_misclosure
    };

    if min_rel_prec > 0.0 && !exact_closure && rel_prec_denom < min_rel_prec {
        return Err(format!(
            "Linear misclosure ({linear_misclosure:.4} m) fails minimum relative precision (1:{rel_prec_denom:.0} < 1:{min_rel_prec:.0})."
        ));
    }

    let mut corr_e = vec![0.0; n];
    let mut corr_n = vec![0.0; n];
    match project.adjustment_method {
        AdjustmentMethod::Bowditch => {
            for i in 0..n {
                corr_e[i] = -sum_de * (distances[i] / total_dist);
                corr_n[i] = -sum_dn * (distances[i] / total_dist);
            }
        }
        AdjustmentMethod::Transit => {
            if (sum_de.abs() > 1e-15 && sum_abs_de <= 1e-12)
                || (sum_dn.abs() > 1e-15 && sum_abs_dn <= 1e-12)
                || sum_abs_de <= 1e-12
                || sum_abs_dn <= 1e-12
            {
                return Err(
                    "Transit Rule cannot be applied: sum of absolute departures or \
                    sum of absolute latitudes is zero (division by zero). Use Bowditch Rule."
                        .into(),
                );
            }
            for i in 0..n {
                corr_e[i] = -sum_de * (delta_e[i].abs() / sum_abs_de);
                corr_n[i] = -sum_dn * (delta_n[i].abs() / sum_abs_dn);
            }
        }
    }

    let mut adj_de_raw = Vec::with_capacity(n);
    let mut adj_dn_raw = Vec::with_capacity(n);
    let mut sum_corr_e = 0.0;
    let mut sum_corr_n = 0.0;
    let mut sum_adj_de_raw = 0.0;
    let mut sum_adj_dn_raw = 0.0;

    for i in 0..n {
        let ade = delta_e[i] + corr_e[i];
        let adn = delta_n[i] + corr_n[i];
        adj_de_raw.push(ade);
        adj_dn_raw.push(adn);
        sum_corr_e += corr_e[i];
        sum_corr_n += corr_n[i];
        sum_adj_de_raw += ade;
        sum_adj_dn_raw += adn;
    }

    let (disp_adj_de, round_adj_e, ticks_de) =
        controlled_balance_rounding(&adj_de_raw, &distances, project.decimal_places);
    let (disp_adj_dn, round_adj_n, ticks_dn) =
        controlled_balance_rounding(&adj_dn_raw, &distances, project.decimal_places);

    let scale = 10f64.powi(project.decimal_places as i32);
    let sum_ticks_e: i64 = ticks_de.iter().sum();
    let sum_ticks_n: i64 = ticks_dn.iter().sum();
    let total_round_e: f64 = round_adj_e.iter().sum();
    let total_round_n: f64 = round_adj_n.iter().sum();

    let mut e_raw = vec![0.0; n + 1];
    let mut n_raw = vec![0.0; n + 1];
    let mut e_ticks = vec![0i64; n + 1];
    let mut n_ticks = vec![0i64; n + 1];
    let mut e_disp = vec![0.0; n + 1];
    let mut n_disp = vec![0.0; n + 1];

    e_raw[0] = init_easting;
    n_raw[0] = init_northing;
    e_ticks[0] = (init_easting * scale).round() as i64;
    n_ticks[0] = (init_northing * scale).round() as i64;
    e_disp[0] = e_ticks[0] as f64 / scale;
    n_disp[0] = n_ticks[0] as f64 / scale;

    for i in 0..n {
        e_raw[i + 1] = e_raw[i] + adj_de_raw[i];
        n_raw[i + 1] = n_raw[i] + adj_dn_raw[i];
        e_ticks[i + 1] = e_ticks[i] + ticks_de[i];
        n_ticks[i + 1] = n_ticks[i] + ticks_dn[i];
        e_disp[i + 1] = e_ticks[i + 1] as f64 / scale;
        n_disp[i + 1] = n_ticks[i + 1] as f64 / scale;
    }

    if e_ticks[n] != e_ticks[0] || n_ticks[n] != n_ticks[0] {
        return Err("Coordinate closure verification failed at displayed precision.".into());
    }

    let mut sum_en = 0.0;
    let mut sum_ne = 0.0;
    let mut area_terms = Vec::with_capacity(n);
    for i in 0..n {
        let next = (i + 1) % n;
        let term_en = e_raw[i] * n_raw[next];
        let term_ne = n_raw[i] * e_raw[next];
        sum_en += term_en;
        sum_ne += term_ne;
        area_terms.push((term_en, term_ne));
    }

    let signed_double_area = sum_en - sum_ne;
    let area_sq_m = 0.5 * signed_double_area.abs();
    let area_ha = area_sq_m / 10000.0;

    let detected_clockwise = signed_double_area < 0.0;
    if area_sq_m > 1e-6 {
        let expected_cw = project.traverse_direction == TraverseDirection::Clockwise;
        if detected_clockwise != expected_cw {
            return Err(
                "Computed traverse polygon orientation contradicts selected traverse direction \
                (Check clockwise/anticlockwise station ordering or angle convention)."
                    .into(),
            );
        }
    }

    let is_deflection = legacy_angle_type == AngleType::Deflection;
    let exact_corr_sec = angle_corr_per_stn * 3600.0;
    let whole_dist = distribute_whole_seconds(exact_corr_sec.round() as i64 * n as i64, n);
    let mut stations = Vec::with_capacity(n);
    for i in 0..n {
        let next = (i + 1) % n;
        let elev = if i == 0 && elevations[0].is_none() {
            init_elevation
        } else {
            elevations[i]
        };

        stations.push(StationResult {
            index: i,
            station_name: stn_names[i].clone(),
            line_name: format!("{}-{}", stn_names[i], stn_names[next]),
            obs_angle_deg: obs_angles[i],
            obs_angle_dms: format_dms(obs_angles[i], false, is_deflection),
            angle_correction_deg: angle_corr_per_stn,
            exact_angle_corr_sec: exact_corr_sec,
            whole_angle_corr_sec: whole_dist[i],
            corr_angle_deg: corr_angles[i],
            corr_angle_dms: format_dms(corr_angles[i], false, is_deflection),
            corr_angle_exact_dms: format_dms(corr_angles[i], false, is_deflection),
            corr_angle_whole_dms: format_dms_whole(
                obs_angles[i] + whole_dist[i] as f64 / 3600.0,
                false,
                is_deflection,
            ),
            bearing_deg: bearings[i],
            bearing_dms: format_dms(bearings[i], true, false),
            distance: distances[i],
            delta_e_raw: delta_e[i],
            delta_n_raw: delta_n[i],
            corr_e_raw: corr_e[i],
            corr_n_raw: corr_n[i],
            adj_delta_e_raw: adj_de_raw[i],
            adj_delta_n_raw: adj_dn_raw[i],
            rounding_adj_e: round_adj_e[i],
            rounding_adj_n: round_adj_n[i],
            disp_adj_delta_e: disp_adj_de[i],
            disp_adj_delta_n: disp_adj_dn[i],
            easting_raw: e_raw[i],
            northing_raw: n_raw[i],
            disp_easting: e_disp[i],
            disp_northing: n_disp[i],
            next_easting_raw: e_raw[i + 1],
            next_northing_raw: n_raw[i + 1],
            disp_next_easting: e_disp[i + 1],
            disp_next_northing: n_disp[i + 1],
            elevation: elev,
            area_term_en: area_terms[i].0,
            area_term_ne: area_terms[i].1,
            remarks: remarks_vec[i].clone(),
        });
    }

    let warning_message = if !exact_closure && rel_prec_denom < 2000.0 {
        format!(
            "Advisory: Relative precision is 1:{rel_prec_denom:.0} (below 1:2000 tertiary traverse standard)."
        )
    } else {
        String::new()
    };

    let closing_line_bearing = if exact_closure {
        0.0
    } else {
        normalize_bearing((-sum_de).atan2(-sum_dn).to_degrees())
    };
    let theo_minus_obs_deg = theoretical_sum - sum_obs;
    let theo_minus_obs_sec = theo_minus_obs_deg * 3600.0;

    let self_checks = build_self_checks(
        true,
        angular_misclosure_sec.abs() <= max_allow_sec,
        angular_misclosure_sec,
        max_allow_sec,
        (sum_corr_angles - theoretical_sum).abs() * 3600.0,
        linear_misclosure,
        exact_closure,
        rel_prec_denom,
        2000.0,
        sum_adj_dn_raw,
        sum_adj_de_raw,
        area_sq_m,
        TraverseType::ClosedLoop,
        DistanceUnit::Meters,
        Vec::new(),
    );

    Ok(TraverseResult {
        version_used: AppVersion::Legacy,
        traverse_type: TraverseType::ClosedLoop,
        distance_unit: DistanceUnit::Meters,
        seconds_precision: SecondsPrecision::DecimalSeconds,
        warning_message,
        decimal_places: project.decimal_places,
        adjustment_method: project.adjustment_method,
        angle_type: legacy_angle_type,
        obs_direction: project.obs_direction,
        traverse_direction: project.traverse_direction,
        sum_obs_angles_deg: sum_obs,
        sum_obs_dms: format_dms(sum_obs, false, is_deflection),
        theoretical_angle_sum_deg: theoretical_sum,
        theoretical_sum_dms: format_dms(theoretical_sum, false, is_deflection),
        angular_misclosure_deg,
        angular_misclosure_sec,
        theoretical_minus_observed_deg: theo_minus_obs_deg,
        theoretical_minus_observed_sec: theo_minus_obs_sec,
        misclosure_dms: format_dms(theo_minus_obs_deg, false, false),
        angle_correction_per_stn_deg: angle_corr_per_stn,
        exact_corr_per_angle_sec: exact_corr_sec,
        whole_corr_distribution: whole_dist,
        sum_corr_angles_deg: sum_corr_angles,
        sum_corr_exact_dms: format_dms(sum_corr_angles, false, is_deflection),
        sum_corr_whole_dms: format_dms_whole(sum_corr_angles, false, is_deflection),
        allowable_misclosure_sec: max_allow_sec,
        angular_pass: angular_misclosure_sec.abs() <= max_allow_sec,
        init_bearing_deg: init_bearing,
        init_bearing_dms: format_dms(init_bearing, true, false),
        closing_bearing_check_deg: closing_bearing_check,
        closing_bearing_dms: format_dms(closing_bearing_check, true, false),
        bearing_closure_err_deg: bearing_closure_err,
        total_distance: total_dist,
        sum_delta_e: sum_de,
        sum_delta_n: sum_dn,
        sum_abs_delta_e: sum_abs_de,
        sum_abs_delta_n: sum_abs_dn,
        sum_corr_e_raw: sum_corr_e,
        sum_corr_n_raw: sum_corr_n,
        sum_adj_delta_e_raw: sum_adj_de_raw,
        sum_adj_delta_n_raw: sum_adj_dn_raw,
        sum_disp_adj_delta_e: sum_ticks_e as f64 / scale,
        sum_disp_adj_delta_n: sum_ticks_n as f64 / scale,
        total_rounding_adj_e: total_round_e,
        total_rounding_adj_n: total_round_n,
        linear_misclosure,
        closing_line_distance: linear_misclosure,
        closing_line_bearing_deg: closing_line_bearing,
        closing_line_bearing_dms: format_dms(closing_line_bearing, true, false),
        is_exact_closure: exact_closure,
        relative_precision_denom: rel_prec_denom,
        closing_easting_raw: e_raw[n],
        closing_northing_raw: n_raw[n],
        disp_closing_easting: e_disp[n],
        disp_closing_northing: n_disp[n],
        coord_closure_err_e: e_disp[n] - e_disp[0],
        coord_closure_err_n: n_disp[n] - n_disp[0],
        sum_area_en: sum_en,
        sum_area_ne: sum_ne,
        signed_double_area,
        area_sq_m,
        area_hectares: area_ha,
        detected_clockwise,
        self_checks,
        stations,
    })
}

fn parse_station_angle_advanced(
    st: &crate::models::StationInput,
    mode: AngleInputMode,
    angle_type: AngleType,
    row_idx: usize,
    name: &str,
) -> Result<f64, String> {
    let raw_val = match mode {
        AngleInputMode::DecimalDegrees => {
            if !st.angle_decimal.trim().is_empty() {
                parse_flexible_angle_text(&st.angle_decimal)?
            } else if !st.angle_deg.trim().is_empty() {
                parse_dms_triplet(st, angle_type, row_idx, name)?
            } else {
                return Err(format!(
                    "Missing angle at row {} ('{name}'). Enter decimal degrees (e.g. 97.6569) or switch to DMS.",
                    row_idx + 1
                ));
            }
        }
        AngleInputMode::Dms => {
            let d_trim = st.angle_deg.trim();
            if d_trim.contains('°')
                || d_trim.contains('\'')
                || d_trim.contains('"')
                || d_trim.contains(' ')
                || d_trim.to_ascii_uppercase().starts_with('N')
                || d_trim.to_ascii_uppercase().starts_with('S')
            {
                parse_flexible_angle_text(d_trim)?
            } else if !d_trim.is_empty() || !st.angle_min.trim().is_empty() || !st.angle_sec.trim().is_empty() {
                parse_dms_triplet(st, angle_type, row_idx, name)?
            } else if !st.angle_decimal.trim().is_empty() {
                parse_flexible_angle_text(&st.angle_decimal)?
            } else {
                return Err(format!(
                    "Missing horizontal angle at row {} ('{name}'). Enter Degrees, Minutes, Seconds (e.g. 97, 39, 25).",
                    row_idx + 1
                ));
            }
        }
    };

    match angle_type {
        AngleType::Deflection => {
            if raw_val.abs() >= 180.0 {
                return Err(format!(
                    "Deflection angle at station '{name}' must have magnitude < 180°."
                ));
            }
            if mode == AngleInputMode::DecimalDegrees && raw_val < 0.0 {
                Ok(raw_val)
            } else if st.deflection_dir < 0 && raw_val > 0.0 {
                Ok(-raw_val)
            } else {
                Ok(raw_val)
            }
        }
        AngleType::Bearing | AngleType::Azimuth => Ok(normalize_bearing(raw_val)),
        AngleType::Interior | AngleType::Exterior => {
            if raw_val <= 0.0 || raw_val >= 360.0 {
                return Err(format!(
                    "Angle at station '{name}' ({raw_val:.4}°) must be strictly between 0° and 360°."
                ));
            }
            Ok(raw_val)
        }
    }
}

fn parse_dms_triplet(
    st: &crate::models::StationInput,
    angle_type: AngleType,
    row_idx: usize,
    name: &str,
) -> Result<f64, String> {
    let d_str = st.angle_deg.trim();
    let m_str = st.angle_min.trim();
    let s_str = st.angle_sec.trim();
    if d_str.is_empty() {
        return Err(format!("Missing degrees at station row {} ('{name}').", row_idx + 1));
    }
    let d: i32 = d_str
        .parse()
        .map_err(|_| format!("Invalid degrees '{d_str}' at station '{name}' (row {}).", row_idx + 1))?;
    let m: i32 = if m_str.is_empty() {
        0
    } else {
        m_str
            .parse()
            .map_err(|_| format!("Invalid minutes '{m_str}' at station '{name}' (row {}).", row_idx + 1))?
    };
    let sec: f64 = if s_str.is_empty() {
        0.0
    } else {
        s_str
            .parse()
            .map_err(|_| format!("Invalid seconds '{s_str}' at station '{name}' (row {}).", row_idx + 1))?
    };

    if !(0..60).contains(&m) || !sec.is_finite() || !(0.0..60.0).contains(&sec) {
        return Err(format!(
            "Minutes (0-59) or seconds (0-<60) out of range at station '{name}'."
        ));
    }

    if angle_type == AngleType::Deflection {
        if !(0..180).contains(&d) {
            return Err(format!("Deflection degrees at '{name}' must be 0 to 179."));
        }
        let mag = d as f64 + m as f64 / 60.0 + sec / 3600.0;
        Ok(if st.deflection_dir >= 0 { mag } else { -mag })
    } else {
        if !(0..360).contains(&d) {
            return Err(format!("Degrees at '{name}' must be 0 to 359."));
        }
        Ok(d as f64 + m as f64 / 60.0 + sec / 3600.0)
    }
}

fn parse_optional_bearing(
    deg: &str,
    min: &str,
    sec: &str,
    dec: &str,
    mode: AngleInputMode,
    label: &str,
) -> Result<Option<f64>, String> {
    match mode {
        AngleInputMode::DecimalDegrees => {
            if dec.trim().is_empty() && deg.trim().is_empty() {
                return Ok(None);
            }
            if !dec.trim().is_empty() {
                return Ok(Some(normalize_bearing(parse_flexible_angle_text(dec)?)));
            }
        }
        AngleInputMode::Dms => {
            if deg.trim().is_empty() && min.trim().is_empty() && sec.trim().is_empty() && dec.trim().is_empty() {
                return Ok(None);
            }
            if deg.trim().contains('°')
                || deg.trim().contains('\'')
                || deg.trim().contains(' ')
                || deg.trim().to_ascii_uppercase().starts_with('N')
                || deg.trim().to_ascii_uppercase().starts_with('S')
            {
                return Ok(Some(normalize_bearing(parse_flexible_angle_text(deg)?)));
            }
        }
    }

    if deg.trim().is_empty() {
        if !dec.trim().is_empty() {
            return Ok(Some(normalize_bearing(parse_flexible_angle_text(dec)?)));
        }
        return Ok(None);
    }

    let d: i32 = deg
        .trim()
        .parse()
        .map_err(|_| format!("Invalid {label} degrees '{}'.", deg.trim()))?;
    let m: i32 = if min.trim().is_empty() {
        0
    } else {
        min.trim()
            .parse()
            .map_err(|_| format!("Invalid {label} minutes '{}'.", min.trim()))?
    };
    let s: f64 = if sec.trim().is_empty() {
        0.0
    } else {
        sec.trim()
            .parse()
            .map_err(|_| format!("Invalid {label} seconds '{}'.", sec.trim()))?
    };
    if !(0..360).contains(&d) || !(0..60).contains(&m) || !s.is_finite() || !(0.0..60.0).contains(&s) {
        return Err(format!("{label} DMS out of range (Deg 0-359, Min 0-59, Sec 0-<60)."));
    }
    Ok(Some(normalize_bearing(d as f64 + m as f64 / 60.0 + s / 3600.0)))
}

#[allow(clippy::too_many_arguments)]
fn build_self_checks(
    has_valid_inputs: bool,
    angular_pass: bool,
    misclosure_sec: f64,
    allowable_sec: f64,
    adjusted_sum_diff_sec: f64,
    linear_misclosure: f64,
    exact_closure: bool,
    rel_prec_denom: f64,
    min_prec_warn: f64,
    sum_adj_lat: f64,
    sum_adj_dep: f64,
    area_sq: f64,
    traverse_type: TraverseType,
    unit: DistanceUnit,
    extra_warnings: Vec<SelfCheckItem>,
) -> Vec<SelfCheckItem> {
    let mut checks = Vec::new();

    checks.push(SelfCheckItem {
        label: "Input Validation".into(),
        status: if has_valid_inputs {
            SelfCheckStatus::Pass
        } else {
            SelfCheckStatus::Fail
        },
        detail: if has_valid_inputs {
            "All station names, angles, and distances are valid.".into()
        } else {
            "Fix highlighted blank or invalid fields.".into()
        },
    });

    if traverse_type == TraverseType::Open {
        checks.push(SelfCheckItem {
            label: "Angular Misclosure".into(),
            status: SelfCheckStatus::Pass,
            detail: "Open traverse — no closed angular loop constraint.".into(),
        });
    } else {
        checks.push(SelfCheckItem {
            label: "Angular Misclosure vs Tolerance".into(),
            status: if angular_pass {
                SelfCheckStatus::Pass
            } else {
                SelfCheckStatus::Fail
            },
            detail: format!(
                "Misclosure = {:+.2}\" vs Allowable = ±{:.2}\"",
                misclosure_sec, allowable_sec
            ),
        });

        checks.push(SelfCheckItem {
            label: "Adjusted Angle Sum Check".into(),
            status: if adjusted_sum_diff_sec.abs() < 1e-4 {
                SelfCheckStatus::Pass
            } else {
                SelfCheckStatus::Fail
            },
            detail: format!("Sum residual = {:.6}\"", adjusted_sum_diff_sec),
        });
    }

    let prec_status = if traverse_type == TraverseType::Open {
        SelfCheckStatus::Pass
    } else if exact_closure || rel_prec_denom >= min_prec_warn.max(1.0) {
        SelfCheckStatus::Pass
    } else {
        SelfCheckStatus::Warn
    };
    let prec_detail = if traverse_type == TraverseType::Open {
        format!(
            "Open-end closing line = {:.4} {}",
            linear_misclosure,
            unit.abbr()
        )
    } else if exact_closure {
        format!("Linear misclosure = 0.0000 {} (Exact closure)", unit.abbr())
    } else {
        format!(
            "Linear misclosure = {:.4} {} | Precision = 1 : {:.0}",
            linear_misclosure,
            unit.abbr(),
            rel_prec_denom
        )
    };
    checks.push(SelfCheckItem {
        label: "Linear Misclosure & Precision Ratio".into(),
        status: prec_status,
        detail: prec_detail,
    });

    if traverse_type == TraverseType::ClosedLoop {
        let lat_ok = sum_adj_lat.abs() < 1e-6;
        let dep_ok = sum_adj_dep.abs() < 1e-6;
        checks.push(SelfCheckItem {
            label: "Adjusted ΣΔN ≈ 0 & ΣΔE ≈ 0".into(),
            status: if lat_ok && dep_ok {
                SelfCheckStatus::Pass
            } else {
                SelfCheckStatus::Fail
            },
            detail: format!("ΣAdj ΔN = {sum_adj_lat:+.8} | ΣAdj ΔE = {sum_adj_dep:+.8}"),
        });

        checks.push(SelfCheckItem {
            label: "Area Calculation (Shoelace)".into(),
            status: if area_sq > 0.0 && area_sq.is_finite() {
                SelfCheckStatus::Pass
            } else {
                SelfCheckStatus::Warn
            },
            detail: format!(
                "{area_sq:.3} {} ({:.5} {})",
                unit.area_unit(),
                area_sq / unit.large_area_divisor(),
                unit.large_area_unit()
            ),
        });
    }

    checks.extend(extra_warnings);
    checks
}

/// Upgraded New/Advanced engine supporting ClosedLoop, Link, and Open traverses,
/// Interior/Exterior/Deflection/Bearing/Azimuth, DMS/Decimal Degrees, m/ft,
/// exact decimal-second & whole-second largest-remainder angle distribution,
/// `a * sqrt(n)` tolerance check, closing-line bearing & distance, and global self-checks.
pub fn compute_traverse_advanced(project: &TraverseProject) -> Result<TraverseResult, String> {
    let n = project.stations.len();
    let min_stations = if project.traverse_type == TraverseType::ClosedLoop {
        3
    } else {
        1
    };
    if n < min_stations {
        return Err(format!(
            "A {} traverse requires at least {} station(s).",
            match project.traverse_type {
                TraverseType::ClosedLoop => "Closed Loop",
                TraverseType::Link => "Link",
                TraverseType::Open => "Open",
            },
            min_stations
        ));
    }

    if !(2..=6).contains(&project.decimal_places) {
        return Err("Display decimal places must be between 2 and 6.".into());
    }

    let init_easting: f64 = if project.init_easting.trim().is_empty() {
        0.0
    } else {
        project
            .init_easting
            .trim()
            .parse()
            .map_err(|_| "Initial Easting must be a valid number (or leave blank for 0.000).".to_string())?
    };
    let init_northing: f64 = if project.init_northing.trim().is_empty() {
        0.0
    } else {
        project
            .init_northing
            .trim()
            .parse()
            .map_err(|_| "Initial Northing must be a valid number (or leave blank for 0.000).".to_string())?
    };
    let init_elevation: Option<f64> = if project.init_elevation.trim().is_empty() {
        None
    } else {
        Some(
            project
                .init_elevation
                .trim()
                .parse()
                .map_err(|_| "Initial Elevation must be a valid number or left blank.".to_string())?,
        )
    };

    let init_bearing_opt = parse_optional_bearing(
        &project.init_bearing_deg,
        &project.init_bearing_min,
        &project.init_bearing_sec,
        &project.init_bearing_decimal,
        project.angle_input_mode,
        "Initial Bearing",
    )?;

    let end_bearing_opt = if project.traverse_type == TraverseType::Link && project.has_closing_bearing {
        parse_optional_bearing(
            &project.end_bearing_deg,
            &project.end_bearing_min,
            &project.end_bearing_sec,
            &project.end_bearing_decimal,
            project.angle_input_mode,
            "Closing Bearing",
        )?
    } else {
        None
    };

    let end_coords_opt: Option<(f64, f64)> =
        if project.traverse_type == TraverseType::Link && project.has_closing_coords {
            let ee: f64 = project
                .end_easting
                .trim()
                .parse()
                .map_err(|_| "Closing Easting must be a valid number for a Link traverse.".to_string())?;
            let en: f64 = project
                .end_northing
                .trim()
                .parse()
                .map_err(|_| "Closing Northing must be a valid number for a Link traverse.".to_string())?;
            Some((ee, en))
        } else {
            None
        };

    let tol_a = project
        .tolerance_constant_a
        .trim()
        .parse::<f64>()
        .ok()
        .filter(|v| v.is_finite() && *v > 0.0)
        .unwrap_or(60.0);
    let allowable_sec = tol_a * (n as f64).sqrt();

    let min_rel_prec = project
        .min_relative_precision
        .trim()
        .parse::<f64>()
        .ok()
        .filter(|v| v.is_finite() && *v > 0.0)
        .unwrap_or(2000.0);

    let mut stn_names = Vec::with_capacity(n);
    let mut seen_names = HashSet::new();
    let mut obs_angles = Vec::with_capacity(n);
    let mut distances = Vec::with_capacity(n);
    let mut elevations = Vec::with_capacity(n);
    let mut remarks_vec = Vec::with_capacity(n);

    for (i, st) in project.stations.iter().enumerate() {
        let name = st.station_name.trim().to_string();
        if name.is_empty() {
            return Err(format!("Missing station name at row {}. Enter a unique station ID (e.g. A, B, P1).", i + 1));
        }
        let key = name.to_ascii_lowercase();
        if !seen_names.insert(key) {
            return Err(format!("Duplicate station name '{name}' at row {}. Rename so each station is unique.", i + 1));
        }
        stn_names.push(name.clone());

        let ang = parse_station_angle_advanced(st, project.angle_input_mode, project.angle_type, i, &name)?;
        obs_angles.push(ang);

        let dist_str = st.distance.trim();
        let dist: f64 = if dist_str.is_empty() {
            return Err(format!(
                "Missing distance at row {} ('{name}'). Enter a positive leg distance in {}.",
                i + 1,
                project.distance_unit.abbr()
            ));
        } else {
            dist_str.parse().map_err(|_| {
                format!(
                    "Invalid distance '{dist_str}' at station '{name}'. Enter a number > 0."
                )
            })?
        };
        if !dist.is_finite() || dist <= 0.0 {
            return Err(format!(
                "Distance at station '{name}' must be strictly positive (> 0 {}).",
                project.distance_unit.abbr()
            ));
        }
        distances.push(dist);

        let elev = if st.elevation.trim().is_empty() {
            None
        } else {
            let z: f64 = st.elevation.trim().parse().map_err(|_| {
                format!("Invalid elevation '{}' at station '{name}'.", st.elevation.trim())
            })?;
            Some(z)
        };
        elevations.push(elev);
        remarks_vec.push(st.remarks.trim().to_string());
    }

    let is_deflection = project.angle_type == AngleType::Deflection;
    let is_direct_bearing = matches!(project.angle_type, AngleType::Bearing | AngleType::Azimuth);
    let init_bearing = init_bearing_opt.unwrap_or_else(|| {
        if is_direct_bearing {
            obs_angles[0]
        } else {
            0.0
        }
    });

    let sum_obs: f64 = obs_angles.iter().sum();

    // Compute theoretical sum & angular misclosure (Theoretical - Observed)
    let (theoretical_sum, theo_minus_obs_deg, has_angle_adjustment) = match (project.traverse_type, project.angle_type) {
        (TraverseType::ClosedLoop, AngleType::Interior) => {
            let th = (n - 2) as f64 * 180.0;
            (th, th - sum_obs, true)
        }
        (TraverseType::ClosedLoop, AngleType::Exterior) => {
            let th = (n + 2) as f64 * 180.0;
            (th, th - sum_obs, true)
        }
        (TraverseType::ClosedLoop, AngleType::Deflection) => {
            let th = if project.traverse_direction == TraverseDirection::Clockwise {
                360.0
            } else {
                -360.0
            };
            (th, th - sum_obs, true)
        }
        (TraverseType::Link, AngleType::Interior | AngleType::Exterior | AngleType::Deflection) => {
            if let Some(end_b) = end_bearing_opt {
                let mut b = init_bearing;
                for &ang in &obs_angles {
                    b = next_bearing_from_angle(b, ang, project.angle_type, project.obs_direction);
                }
                let diff = shortest_angular_diff(end_b, b);
                (sum_obs + diff, diff, true)
            } else {
                (sum_obs, 0.0, false)
            }
        }
        _ => (sum_obs, 0.0, false),
    };

    let theo_minus_obs_sec = theo_minus_obs_deg * 3600.0;
    let obs_minus_theo_deg = -theo_minus_obs_deg;
    let obs_minus_theo_sec = -theo_minus_obs_sec;

    let exact_corr_per_angle_sec = if has_angle_adjustment {
        theo_minus_obs_sec / n as f64
    } else {
        0.0
    };
    let exact_corr_deg = exact_corr_per_angle_sec / 3600.0;

    let total_whole_sec = theo_minus_obs_sec.round() as i64;
    let whole_corr_distribution = if has_angle_adjustment {
        distribute_whole_seconds(total_whole_sec, n)
    } else {
        vec![0; n]
    };

    // Exact adjusted angles & whole-second adjusted angles
    let mut exact_corr_angles = Vec::with_capacity(n);
    let mut whole_corr_angles = Vec::with_capacity(n);
    for i in 0..n {
        exact_corr_angles.push(obs_angles[i] + exact_corr_deg);
        whole_corr_angles.push(obs_angles[i] + whole_corr_distribution[i] as f64 / 3600.0);
    }

    // Active adjusted angles used downstream based on SecondsPrecision setting
    let active_corr_angles: &Vec<f64> = match project.seconds_precision {
        SecondsPrecision::DecimalSeconds => &exact_corr_angles,
        SecondsPrecision::WholeSeconds => &whole_corr_angles,
    };

    let sum_corr_exact: f64 = exact_corr_angles.iter().sum();
    let sum_corr_whole: f64 = whole_corr_angles.iter().sum();
    let sum_corr_active: f64 = active_corr_angles.iter().sum();

    let angular_pass = if has_angle_adjustment {
        theo_minus_obs_sec.abs() <= allowable_sec + 1e-9
    } else {
        true
    };

    let mut extra_warnings = Vec::new();
    let mut warning_messages = Vec::new();

    if has_angle_adjustment && !angular_pass {
        warning_messages.push(format!(
            "Angular misclosure ({:+.2}\") exceeds tolerance (±{:.2}\" = {tol_a}*√{n}).",
            theo_minus_obs_sec, allowable_sec
        ));
    }

    // Check convention consistency in ClosedLoop without aborting angle adjustment display
    if project.traverse_type == TraverseType::ClosedLoop && !is_direct_bearing {
        if project.angle_type == AngleType::Interior {
            if project.traverse_direction == TraverseDirection::Clockwise
                && project.obs_direction == ObsDirection::Clockwise
            {
                extra_warnings.push(SelfCheckItem {
                    label: "Angle Convention Check".into(),
                    status: SelfCheckStatus::Warn,
                    detail: "For Clockwise traverse, Interior angles are normally measured Anticlockwise (Left). Check Bearing Closure below.".into(),
                });
            } else if project.traverse_direction == TraverseDirection::Anticlockwise
                && project.obs_direction == ObsDirection::Anticlockwise
            {
                extra_warnings.push(SelfCheckItem {
                    label: "Angle Convention Check".into(),
                    status: SelfCheckStatus::Warn,
                    detail: "For Anticlockwise traverse, Interior angles are normally measured Clockwise (Right). Check Bearing Closure below.".into(),
                });
            }
        }
    }

    // Compute bearings
    let mut bearings = vec![0.0; n];
    if is_direct_bearing {
        bearings.copy_from_slice(active_corr_angles);
    } else if project.traverse_type == TraverseType::ClosedLoop {
        bearings[0] = init_bearing;
        for i in 1..n {
            bearings[i] = next_bearing_from_angle(
                bearings[i - 1],
                active_corr_angles[i],
                project.angle_type,
                project.obs_direction,
            );
        }
    } else {
        // Link or Open: station 0 angle turns from initial backsight bearing to leg 0,
        // or if station 0 is first leg with no backsight, first angle turns into leg 0.
        let mut prev = init_bearing;
        for i in 0..n {
            if i == 0 && project.traverse_type == TraverseType::Open && init_bearing_opt.is_some() {
                bearings[0] = init_bearing;
            } else {
                prev = next_bearing_from_angle(
                    prev,
                    active_corr_angles[i],
                    project.angle_type,
                    project.obs_direction,
                );
                bearings[i] = prev;
            }
        }
    }

    let closing_bearing_check = if is_direct_bearing {
        bearings[n - 1]
    } else if project.traverse_type == TraverseType::ClosedLoop {
        next_bearing_from_angle(
            bearings[n - 1],
            active_corr_angles[0],
            project.angle_type,
            project.obs_direction,
        )
    } else {
        bearings[n - 1]
    };

    let bearing_closure_err = match project.traverse_type {
        TraverseType::ClosedLoop if !is_direct_bearing => {
            shortest_angular_diff(closing_bearing_check, init_bearing)
        }
        TraverseType::Link if !is_direct_bearing => {
            if let Some(end_b) = end_bearing_opt {
                shortest_angular_diff(closing_bearing_check, end_b)
            } else {
                0.0
            }
        }
        _ => 0.0,
    };

    if project.traverse_type == TraverseType::ClosedLoop && bearing_closure_err.abs() > 1e-4 {
        extra_warnings.push(SelfCheckItem {
            label: "Bearing Closure Check".into(),
            status: SelfCheckStatus::Fail,
            detail: format!(
                "Closing bearing {} != Initial bearing {} (error = {:.4}°). Toggle Angle Observation (CW/CCW).",
                format_dms(closing_bearing_check, true, false),
                format_dms(init_bearing, true, false),
                bearing_closure_err
            ),
        });
    }

    // Latitudes & Departures
    let mut delta_e = Vec::with_capacity(n);
    let mut delta_n = Vec::with_capacity(n);
    let mut total_dist = 0.0;
    let mut sum_de = 0.0;
    let mut sum_dn = 0.0;
    let mut sum_abs_de = 0.0;
    let mut sum_abs_dn = 0.0;

    for i in 0..n {
        let rad = bearings[i].to_radians();
        let de = distances[i] * rad.sin();
        let dn = distances[i] * rad.cos();
        delta_e.push(de);
        delta_n.push(dn);
        total_dist += distances[i];
        sum_de += de;
        sum_dn += dn;
        sum_abs_de += de.abs();
        sum_abs_dn += dn.abs();
    }

    // Misclosure vector depending on traverse type
    let (err_e, err_n, apply_coord_adjustment) = match project.traverse_type {
        TraverseType::ClosedLoop => (sum_de, sum_dn, true),
        TraverseType::Link => {
            if let Some((end_e, end_n)) = end_coords_opt {
                let target_de = end_e - init_easting;
                let target_dn = end_n - init_northing;
                (sum_de - target_de, sum_dn - target_dn, true)
            } else {
                (0.0, 0.0, false)
            }
        }
        TraverseType::Open => (0.0, 0.0, false),
    };

    let linear_misclosure = if project.traverse_type == TraverseType::Open {
        sum_de.hypot(sum_dn)
    } else {
        err_e.hypot(err_n)
    };
    let exact_closure = linear_misclosure < 1e-12;
    let rel_prec_denom = if exact_closure || !apply_coord_adjustment {
        0.0
    } else {
        total_dist / linear_misclosure
    };

    let closing_line_bearing = if project.traverse_type == TraverseType::Open {
        if linear_misclosure < 1e-12 {
            0.0
        } else {
            normalize_bearing(sum_de.atan2(sum_dn).to_degrees())
        }
    } else if exact_closure {
        0.0
    } else {
        normalize_bearing((-err_e).atan2(-err_n).to_degrees())
    };

    let mut corr_e = vec![0.0; n];
    let mut corr_n = vec![0.0; n];
    if apply_coord_adjustment {
        match project.adjustment_method {
            AdjustmentMethod::Bowditch => {
                for i in 0..n {
                    corr_e[i] = -err_e * (distances[i] / total_dist);
                    corr_n[i] = -err_n * (distances[i] / total_dist);
                }
            }
            AdjustmentMethod::Transit => {
                if sum_abs_de <= 1e-12 || sum_abs_dn <= 1e-12 {
                    extra_warnings.push(SelfCheckItem {
                        label: "Transit Rule Fallback".into(),
                        status: SelfCheckStatus::Warn,
                        detail: "Σ|ΔE| or Σ|ΔN| is zero; used Bowditch proportions to avoid division by zero.".into(),
                    });
                    for i in 0..n {
                        corr_e[i] = -err_e * (distances[i] / total_dist);
                        corr_n[i] = -err_n * (distances[i] / total_dist);
                    }
                } else {
                    for i in 0..n {
                        corr_e[i] = -err_e * (delta_e[i].abs() / sum_abs_de);
                        corr_n[i] = -err_n * (delta_n[i].abs() / sum_abs_dn);
                    }
                }
            }
        }
    }

    let mut adj_de_raw = Vec::with_capacity(n);
    let mut adj_dn_raw = Vec::with_capacity(n);
    let mut sum_corr_e = 0.0;
    let mut sum_corr_n = 0.0;
    let mut sum_adj_de_raw = 0.0;
    let mut sum_adj_dn_raw = 0.0;

    for i in 0..n {
        let ade = delta_e[i] + corr_e[i];
        let adn = delta_n[i] + corr_n[i];
        adj_de_raw.push(ade);
        adj_dn_raw.push(adn);
        sum_corr_e += corr_e[i];
        sum_corr_n += corr_n[i];
        sum_adj_de_raw += ade;
        sum_adj_dn_raw += adn;
    }

    let scale = 10f64.powi(project.decimal_places as i32);
    let (disp_adj_de, round_adj_e, ticks_de, disp_adj_dn, round_adj_n, ticks_dn) =
        if project.traverse_type == TraverseType::ClosedLoop {
            let (de_d, re, te) = controlled_balance_rounding(&adj_de_raw, &distances, project.decimal_places);
            let (dn_d, rn, tn) = controlled_balance_rounding(&adj_dn_raw, &distances, project.decimal_places);
            (de_d, re, te, dn_d, rn, tn)
        } else {
            let mut de_d = vec![0.0; n];
            let mut dn_d = vec![0.0; n];
            let mut te = vec![0i64; n];
            let mut tn = vec![0i64; n];
            for i in 0..n {
                te[i] = (adj_de_raw[i] * scale).round() as i64;
                tn[i] = (adj_dn_raw[i] * scale).round() as i64;
                de_d[i] = te[i] as f64 / scale;
                dn_d[i] = tn[i] as f64 / scale;
            }
            (de_d, vec![0.0; n], te, dn_d, vec![0.0; n], tn)
        };

    let sum_ticks_e: i64 = ticks_de.iter().sum();
    let sum_ticks_n: i64 = ticks_dn.iter().sum();
    let total_round_e: f64 = round_adj_e.iter().sum();
    let total_round_n: f64 = round_adj_n.iter().sum();

    let mut e_raw = vec![0.0; n + 1];
    let mut n_raw = vec![0.0; n + 1];
    let mut e_disp = vec![0.0; n + 1];
    let mut n_disp = vec![0.0; n + 1];

    e_raw[0] = init_easting;
    n_raw[0] = init_northing;
    e_disp[0] = (init_easting * scale).round() / scale;
    n_disp[0] = (init_northing * scale).round() / scale;

    for i in 0..n {
        e_raw[i + 1] = e_raw[i] + adj_de_raw[i];
        n_raw[i + 1] = n_raw[i] + adj_dn_raw[i];
        e_disp[i + 1] = (e_raw[i + 1] * scale).round() / scale;
        n_disp[i + 1] = (n_raw[i + 1] * scale).round() / scale;
    }

    if project.traverse_type == TraverseType::ClosedLoop {
        // Ensure displayed coordinates step consistently with balanced ticks
        let mut et = (init_easting * scale).round() as i64;
        let mut nt = (init_northing * scale).round() as i64;
        e_disp[0] = et as f64 / scale;
        n_disp[0] = nt as f64 / scale;
        for i in 0..n {
            et += ticks_de[i];
            nt += ticks_dn[i];
            e_disp[i + 1] = et as f64 / scale;
            n_disp[i + 1] = nt as f64 / scale;
        }
    }

    let (sum_en, sum_ne, signed_double_area, area_sq_m, area_terms) =
        if project.traverse_type == TraverseType::ClosedLoop && n >= 3 {
            let mut sen = 0.0;
            let mut sne = 0.0;
            let mut terms = Vec::with_capacity(n);
            for i in 0..n {
                let next = (i + 1) % n;
                let ten = e_raw[i] * n_raw[next];
                let tne = n_raw[i] * e_raw[next];
                sen += ten;
                sne += tne;
                terms.push((ten, tne));
            }
            let sda = sen - sne;
            (sen, sne, sda, 0.5 * sda.abs(), terms)
        } else {
            (0.0, 0.0, 0.0, 0.0, vec![(0.0, 0.0); n])
        };

    let area_ha = area_sq_m / project.distance_unit.large_area_divisor();
    let detected_clockwise = signed_double_area < 0.0;

    let whole_fmt = project.seconds_precision == SecondsPrecision::WholeSeconds;
    let mut stations = Vec::with_capacity(n);
    for i in 0..n {
        let next = (i + 1) % n;
        let line_name = if project.traverse_type == TraverseType::ClosedLoop {
            format!("{}-{}", stn_names[i], stn_names[next])
        } else {
            format!("{}-Leg{}", stn_names[i], i + 1)
        };
        let elev = if i == 0 && elevations[0].is_none() {
            init_elevation
        } else {
            elevations[i]
        };

        let obs_dms = if whole_fmt {
            format_dms_whole(obs_angles[i], is_direct_bearing, is_deflection)
        } else {
            format_dms(obs_angles[i], is_direct_bearing, is_deflection)
        };
        let corr_exact_dms = format_dms(exact_corr_angles[i], is_direct_bearing, is_deflection);
        let corr_whole_dms = format_dms_whole(whole_corr_angles[i], is_direct_bearing, is_deflection);
        let active_corr_dms = if whole_fmt {
            corr_whole_dms.clone()
        } else {
            corr_exact_dms.clone()
        };

        stations.push(StationResult {
            index: i,
            station_name: stn_names[i].clone(),
            line_name,
            obs_angle_deg: obs_angles[i],
            obs_angle_dms: obs_dms,
            angle_correction_deg: active_corr_angles[i] - obs_angles[i],
            exact_angle_corr_sec: exact_corr_per_angle_sec,
            whole_angle_corr_sec: whole_corr_distribution[i],
            corr_angle_deg: active_corr_angles[i],
            corr_angle_dms: active_corr_dms,
            corr_angle_exact_dms: corr_exact_dms,
            corr_angle_whole_dms: corr_whole_dms,
            bearing_deg: bearings[i],
            bearing_dms: format_dms(bearings[i], true, false),
            distance: distances[i],
            delta_e_raw: delta_e[i],
            delta_n_raw: delta_n[i],
            corr_e_raw: corr_e[i],
            corr_n_raw: corr_n[i],
            adj_delta_e_raw: adj_de_raw[i],
            adj_delta_n_raw: adj_dn_raw[i],
            rounding_adj_e: round_adj_e[i],
            rounding_adj_n: round_adj_n[i],
            disp_adj_delta_e: disp_adj_de[i],
            disp_adj_delta_n: disp_adj_dn[i],
            easting_raw: e_raw[i],
            northing_raw: n_raw[i],
            disp_easting: e_disp[i],
            disp_northing: n_disp[i],
            next_easting_raw: e_raw[i + 1],
            next_northing_raw: n_raw[i + 1],
            disp_next_easting: e_disp[i + 1],
            disp_next_northing: n_disp[i + 1],
            elevation: elev,
            area_term_en: area_terms[i].0,
            area_term_ne: area_terms[i].1,
            remarks: remarks_vec[i].clone(),
        });
    }

    if apply_coord_adjustment && !exact_closure && rel_prec_denom < min_rel_prec {
        warning_messages.push(format!(
            "Precision 1:{rel_prec_denom:.0} is below target 1:{min_rel_prec:.0}."
        ));
    }

    let adjusted_sum_diff_sec = (sum_corr_active - theoretical_sum) * 3600.0;
    let self_checks = build_self_checks(
        true,
        angular_pass,
        theo_minus_obs_sec,
        allowable_sec,
        adjusted_sum_diff_sec,
        linear_misclosure,
        exact_closure,
        rel_prec_denom,
        min_rel_prec,
        sum_adj_dn_raw,
        sum_adj_de_raw,
        area_sq_m,
        project.traverse_type,
        project.distance_unit,
        extra_warnings,
    );

    Ok(TraverseResult {
        version_used: AppVersion::New,
        traverse_type: project.traverse_type,
        distance_unit: project.distance_unit,
        seconds_precision: project.seconds_precision,
        warning_message: warning_messages.join(" "),
        decimal_places: project.decimal_places,
        adjustment_method: project.adjustment_method,
        angle_type: project.angle_type,
        obs_direction: project.obs_direction,
        traverse_direction: project.traverse_direction,
        sum_obs_angles_deg: sum_obs,
        sum_obs_dms: if whole_fmt {
            format_dms_whole(sum_obs, false, is_deflection)
        } else {
            format_dms(sum_obs, false, is_deflection)
        },
        theoretical_angle_sum_deg: theoretical_sum,
        theoretical_sum_dms: if whole_fmt {
            format_dms_whole(theoretical_sum, false, is_deflection)
        } else {
            format_dms(theoretical_sum, false, is_deflection)
        },
        angular_misclosure_deg: obs_minus_theo_deg,
        angular_misclosure_sec: obs_minus_theo_sec,
        theoretical_minus_observed_deg: theo_minus_obs_deg,
        theoretical_minus_observed_sec: theo_minus_obs_sec,
        misclosure_dms: if whole_fmt {
            format_dms_whole(theo_minus_obs_deg, false, false)
        } else {
            format_dms(theo_minus_obs_deg, false, false)
        },
        angle_correction_per_stn_deg: exact_corr_deg,
        exact_corr_per_angle_sec,
        whole_corr_distribution,
        sum_corr_angles_deg: sum_corr_active,
        sum_corr_exact_dms: format_dms(sum_corr_exact, false, is_deflection),
        sum_corr_whole_dms: format_dms_whole(sum_corr_whole, false, is_deflection),
        allowable_misclosure_sec: allowable_sec,
        angular_pass,
        init_bearing_deg: init_bearing,
        init_bearing_dms: format_dms(init_bearing, true, false),
        closing_bearing_check_deg: closing_bearing_check,
        closing_bearing_dms: format_dms(closing_bearing_check, true, false),
        bearing_closure_err_deg: bearing_closure_err,
        total_distance: total_dist,
        sum_delta_e: sum_de,
        sum_delta_n: sum_dn,
        sum_abs_delta_e: sum_abs_de,
        sum_abs_delta_n: sum_abs_dn,
        sum_corr_e_raw: sum_corr_e,
        sum_corr_n_raw: sum_corr_n,
        sum_adj_delta_e_raw: sum_adj_de_raw,
        sum_adj_delta_n_raw: sum_adj_dn_raw,
        sum_disp_adj_delta_e: sum_ticks_e as f64 / scale,
        sum_disp_adj_delta_n: sum_ticks_n as f64 / scale,
        total_rounding_adj_e: total_round_e,
        total_rounding_adj_n: total_round_n,
        linear_misclosure,
        closing_line_distance: linear_misclosure,
        closing_line_bearing_deg: closing_line_bearing,
        closing_line_bearing_dms: format_dms(closing_line_bearing, true, false),
        is_exact_closure: exact_closure,
        relative_precision_denom: rel_prec_denom,
        closing_easting_raw: e_raw[n],
        closing_northing_raw: n_raw[n],
        disp_closing_easting: e_disp[n],
        disp_closing_northing: n_disp[n],
        coord_closure_err_e: e_disp[n] - e_disp[0],
        coord_closure_err_n: n_disp[n] - n_disp[0],
        sum_area_en: sum_en,
        sum_area_ne: sum_ne,
        signed_double_area,
        area_sq_m,
        area_hectares: area_ha,
        detected_clockwise,
        self_checks,
        stations,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::models::StationInput;

    #[test]
    fn sample_bowditch_computes_exact_closure() {
        let project = TraverseProject::create_sample();
        let res = compute_traverse(&project).expect("sample traverse should be valid");
        assert_eq!(res.stations.len(), 5);
        assert!((res.coord_closure_err_e).abs() < 1e-9);
        assert!((res.coord_closure_err_n).abs() < 1e-9);
        assert!((res.sum_disp_adj_delta_e).abs() < 1e-9);
        assert!((res.sum_disp_adj_delta_n).abs() < 1e-9);
        assert!(res.area_sq_m > 0.0);
        assert!(!res.detected_clockwise);
    }

    #[test]
    fn sample_transit_computes_exact_closure() {
        let mut project = TraverseProject::create_sample();
        project.adjustment_method = AdjustmentMethod::Transit;
        let res = compute_traverse(&project).expect("transit sample should be valid");
        assert!((res.coord_closure_err_e).abs() < 1e-9);
        assert!((res.coord_closure_err_n).abs() < 1e-9);
    }

    #[test]
    fn rejects_wrong_interior_convention() {
        let mut project = TraverseProject::create_sample();
        project.traverse_direction = TraverseDirection::Clockwise;
        project.obs_direction = ObsDirection::Clockwise;
        let err = compute_traverse(&project).unwrap_err();
        assert!(err.contains("Incorrect angle convention"));
    }

    #[test]
    fn section_11_test_data_exact_angle_adjustment() {
        let mut project = TraverseProject::default();
        project.traverse_type = TraverseType::ClosedLoop;
        project.angle_type = AngleType::Interior;
        project.obs_direction = ObsDirection::Clockwise;
        project.traverse_direction = TraverseDirection::Anticlockwise;
        project.seconds_precision = SecondsPrecision::WholeSeconds;
        project.tolerance_constant_a = "60".into();
        project.init_bearing_deg = "45".into();
        project.init_bearing_min = "0".into();
        project.init_bearing_sec = "0".into();
        project.init_easting = "1000".into();
        project.init_northing = "1000".into();
        project.stations = vec![
            StationInput { station_name: "A".into(), angle_deg: "97".into(), angle_min: "39".into(), angle_sec: "25".into(), distance: "100".into(), ..Default::default() },
            StationInput { station_name: "B".into(), angle_deg: "112".into(), angle_min: "06".into(), angle_sec: "40".into(), distance: "100".into(), ..Default::default() },
            StationInput { station_name: "C".into(), angle_deg: "125".into(), angle_min: "58".into(), angle_sec: "56".into(), distance: "100".into(), ..Default::default() },
            StationInput { station_name: "D".into(), angle_deg: "105".into(), angle_min: "40".into(), angle_sec: "06".into(), distance: "100".into(), ..Default::default() },
            StationInput { station_name: "E".into(), angle_deg: "98".into(), angle_min: "34".into(), angle_sec: "14".into(), distance: "100".into(), ..Default::default() },
        ];

        let res = compute_traverse_advanced(&project).expect("Section 11 test data must compute");
        assert_eq!(res.sum_obs_dms, "539\u{00B0} 59' 21\"");
        assert_eq!(res.theoretical_sum_dms, "540\u{00B0} 00' 00\"");
        assert!((res.theoretical_minus_observed_sec - 39.0).abs() < 1e-9);
        assert!((res.exact_corr_per_angle_sec - 7.8).abs() < 1e-9);
        assert_eq!(res.whole_corr_distribution, vec![8, 8, 8, 8, 7]);
        assert_eq!(res.sum_corr_whole_dms, "540\u{00B0} 00' 00\"");
        assert_eq!(res.sum_corr_exact_dms, "540\u{00B0} 00' 00.00\"");
        assert!((res.sum_corr_angles_deg - 540.0).abs() < 1e-11);
        assert!(res.angular_pass);
        assert!((res.sum_adj_delta_n_raw).abs() < 1e-10);
        assert!((res.sum_adj_delta_e_raw).abs() < 1e-10);
    }

    #[test]
    fn open_and_link_traverse_compute_cleanly() {
        let mut open = TraverseProject::default();
        open.traverse_type = TraverseType::Open;
        open.angle_type = AngleType::Azimuth;
        open.angle_input_mode = AngleInputMode::DecimalDegrees;
        open.stations = vec![
            StationInput { station_name: "P1".into(), angle_decimal: "90.0".into(), distance: "100".into(), ..Default::default() },
            StationInput { station_name: "P2".into(), angle_decimal: "0.0".into(), distance: "100".into(), ..Default::default() },
        ];
        let res = compute_traverse_advanced(&open).expect("open traverse valid");
        assert!((res.disp_closing_easting - 100.0).abs() < 1e-6);
        assert!((res.disp_closing_northing - 100.0).abs() < 1e-6);
        assert!((res.closing_line_distance - 20000f64.sqrt()).abs() < 1e-6);

        let mut link = open;
        link.traverse_type = TraverseType::Link;
        link.has_closing_coords = true;
        link.end_easting = "100.2".into();
        link.end_northing = "100.0".into();
        let lres = compute_traverse_advanced(&link).expect("link traverse valid");
        assert!((lres.disp_closing_easting - 100.2).abs() < 1e-3);
        assert!((lres.disp_closing_northing - 100.0).abs() < 1e-3);
    }

    #[test]
    fn bearing_converter_handles_quadrantal_and_dms() {
        let c = convert_bearing("N 72°15'20\" E").unwrap();
        assert!((c.wcb_deg - (72.0 + 15.0 / 60.0 + 20.0 / 3600.0)).abs() < 1e-8);
        let c2 = convert_bearing("S 30° 00' 00\" W").unwrap();
        assert!((c2.wcb_deg - 210.0).abs() < 1e-8);
        assert_eq!(format_quadrantal_bearing(210.0), "S 30\u{00B0} 00' 00.00\" W");
    }

    #[test]
    fn negative_whole_second_distribution_and_legacy_json_compat() {
        assert_eq!(distribute_whole_seconds(-39, 5), vec![-8, -8, -8, -8, -7]);
        assert_eq!(distribute_whole_seconds(-39, 5).iter().sum::<i64>(), -39);

        let legacy_json = r#"{
          "projectName": "Old Project",
          "initBearingDeg": "72",
          "initBearingMin": "15",
          "initBearingSec": "20",
          "initEasting": "1000.000",
          "initNorthing": "1000.000",
          "angleType": "Interior",
          "obsDirection": "Clockwise",
          "traverseDirection": "Anticlockwise",
          "adjustmentMethod": "Bowditch",
          "decimalPlaces": 3,
          "stations": [
            {"stationName":"A","angleDeg":"108","angleMin":"24","angleSec":"15","distance":"120"},
            {"stationName":"B","angleDeg":"104","angleMin":"18","angleSec":"35","distance":"100"},
            {"stationName":"C","angleDeg":"112","angleMin":"42","angleSec":"10","distance":"115"},
            {"stationName":"D","angleDeg":"106","angleMin":"51","angleSec":"25","distance":"107.73"},
            {"stationName":"E","angleDeg":"107","angleMin":"43","angleSec":"50","distance":"108.165"}
          ]
        }"#;
        let proj: TraverseProject = serde_json::from_str(legacy_json).expect("legacy JSON must deserialize");
        let leg = compute_traverse_for_version(&proj, AppVersion::Legacy).unwrap();
        let adv = compute_traverse_for_version(&proj, AppVersion::New).unwrap();
        assert!((leg.area_sq_m - adv.area_sq_m).abs() < 1e-4);
    }
}
