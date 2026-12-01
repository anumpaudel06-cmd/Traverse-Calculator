pub mod app;
pub mod engine;
pub mod exporter;
pub mod models;
pub mod plotter;
pub mod steps;

#[cfg(target_os = "android")]
#[no_mangle]
fn android_main(android_app: winit::platform::android::activity::AndroidApp) {
    use eframe::egui;
    use winit::platform::android::EventLoopBuilderExtAndroid;

    let options = eframe::NativeOptions {
        event_loop_builder: Some(Box::new(move |builder| {
            builder.with_android_app(android_app);
        })),
        ..Default::default()
    };

    let _ = eframe::run_native(
        "CTEVT Traverse Computation",
        options,
        Box::new(|cc| {
            cc.egui_ctx.set_visuals(egui::Visuals::light());
            Ok(Box::new(app::TraverseApp::default()))
        }),
    );
}
