use std::collections::HashSet;

use crate::models::{
    AdjustmentMethod, AngleType, ObsDirection, StationResult, TraverseDirection, TraverseProject,
    TraverseResult,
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

fn shortest_angular_diff(a: f64, b: f64) -> f64 {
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

pub fn compute_traverse(project: &TraverseProject) -> Result<TraverseResult, String> {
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

    match project.angle_type {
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
        AngleType::Deflection => {}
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

        let obs_angle = if project.angle_type == AngleType::Deflection {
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
    let theoretical_sum = match project.angle_type {
        AngleType::Interior => (n - 2) as f64 * 180.0,
        AngleType::Exterior => (n + 2) as f64 * 180.0,
        AngleType::Deflection => {
            if project.traverse_direction == TraverseDirection::Clockwise {
                360.0
            } else {
                -360.0
            }
        }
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
        if project.angle_type == AngleType::Interior
            && (sum_obs - (n + 2) as f64 * 180.0).abs() < 5.0
        {
            msg.push_str("Hint: Observed sum matches Exterior angles ((N+2)*180 deg).");
        } else if project.angle_type == AngleType::Exterior
            && (sum_obs - (n - 2) as f64 * 180.0).abs() < 5.0
        {
            msg.push_str("Hint: Observed sum matches Interior angles ((N-2)*180 deg).");
        } else if project.angle_type == AngleType::Deflection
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
            project.angle_type,
            project.obs_direction,
        );
    }

    let closing_bearing_check = next_bearing_from_angle(
        bearings[n - 1],
        corr_angles[0],
        project.angle_type,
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

    let is_deflection = project.angle_type == AngleType::Deflection;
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
            angle_correction_deg: angle_corr_per_stn,
            corr_angle_deg: corr_angles[i],
            corr_angle_dms: format_dms(corr_angles[i], false, is_deflection),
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

    Ok(TraverseResult {
        warning_message,
        decimal_places: project.decimal_places,
        adjustment_method: project.adjustment_method,
        angle_type: project.angle_type,
        obs_direction: project.obs_direction,
        traverse_direction: project.traverse_direction,
        sum_obs_angles_deg: sum_obs,
        theoretical_angle_sum_deg: theoretical_sum,
        angular_misclosure_deg,
        angular_misclosure_sec,
        angle_correction_per_stn_deg: angle_corr_per_stn,
        sum_corr_angles_deg: sum_corr_angles,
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
        stations,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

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
}
