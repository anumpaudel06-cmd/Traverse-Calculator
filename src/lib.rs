pub mod app;
pub mod engine;
pub mod exporter;
pub mod importer;
pub mod models;
pub mod pdf;
pub mod persistence;
pub mod plotter;
pub mod steps;
pub mod tools;

#[cfg(target_os = "android")]
#[no_mangle]
fn android_main(android_app: winit::platform::android::activity::AndroidApp) {
    use winit::platform::android::EventLoopBuilderExtAndroid;

    let internal_dir = android_app.internal_data_path();
    let options = eframe::NativeOptions {
        event_loop_builder: Some(Box::new(move |builder| {
            builder.with_android_app(android_app);
        })),
        ..Default::default()
    };

    let _ = eframe::run_native(
        "Traverse Calculator",
        options,
        Box::new(move |cc| {
            let app = app::TraverseApp::new(internal_dir.clone());
            app.apply_theme(&cc.egui_ctx);
            Ok(Box::new(app))
        }),
    );
}
