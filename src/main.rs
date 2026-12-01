use eframe::egui;
use traverse_calculator::app::TraverseApp;

fn main() -> eframe::Result<()> {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([1200.0, 800.0])
            .with_title("CTEVT Geomatics Traverse Computation Software"),
        ..Default::default()
    };

    eframe::run_native(
        "CTEVT Traverse Computation",
        options,
        Box::new(|cc| {
            cc.egui_ctx.set_visuals(egui::Visuals::light());
            Ok(Box::new(TraverseApp::default()))
        }),
    )
}
