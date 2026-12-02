use eframe::egui;
use traverse_calculator::app::TraverseApp;

fn main() -> eframe::Result<()> {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([1280.0, 840.0])
            .with_title("Traverse Calculator — Geomatics Survey Computation Software"),
        ..Default::default()
    };

    eframe::run_native(
        "Traverse Calculator",
        options,
        Box::new(|cc| {
            let app = TraverseApp::new(None);
            app.apply_theme(&cc.egui_ctx);
            Ok(Box::new(app))
        }),
    )
}
