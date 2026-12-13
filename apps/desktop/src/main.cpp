#include "app_logger.hpp"
#include "main_frame.hpp"

#include <wx/fileconf.h>
#include <wx/stdpaths.h>
#include <wx/wx.h>

#include <ohs/app/lighting_service.hpp>
#include <ohs/app/playback_service.hpp>
#include <ohs/audio/audio_engine.hpp>
#include <ohs/audio/device_selection.hpp>
#include <ohs/dsp/three_band_eq.hpp>
#include <ohs/library/library_manager.hpp>
#include <ohs/log/logger.hpp>
#include <ohs/midi/midi_engine.hpp>
#include <ohs/version.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <utility>

// Logger central de la aplicación (VS-05.5): asíncrono, visible desde cualquier
// módulo del mismo ejecutable y compartido con la UI vía app_logger.hpp.
ohs::log::Logger app_logger;

namespace {

// Composición de la aplicación (VS-07.5): construye los servicios, aplica la
// configuración persistida y crea MainFrame; la ventana vive en main_frame.*.
class App final : public wxApp
{
public:
    bool OnInit() override
    {
        if (auto result = engine_.init(); !result.has_value()) {
            wxMessageBox(wxString::FromUTF8("No se pudo inicializar el motor de audio."),
                         wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
            return false;
        }

        config_ = std::make_unique<wxFileConfig>(
            "ohs-audio-manager", "OHS", wxStandardPaths::Get().GetUserConfigDir() + "/ohs-audio-manager.conf");

        const std::filesystem::path data_dir = wxStandardPaths::Get().GetUserDataDir().ToStdWstring();
        std::filesystem::create_directories(data_dir);
        (void)app_logger.start(data_dir / "ohs-audio-manager.log");
        app_logger.info("aplicación iniciada");
        library_ = std::make_unique<ohs::library::LibraryManager>(data_dir / "library.db");

        // VS-06.5: iluminación sobre la MISMA library.db (segunda conexión; las
        // tablas de iluminación son propias e independientes). Destino sACN persistido.
        lighting_ = std::make_unique<ohs::app::LightingService>(
            data_dir / "library.db",
            config_->Read("lighting/sacn_host", wxString("127.0.0.1")).ToStdString(wxConvUTF8),
            static_cast<std::uint16_t>(config_->Read("lighting/sacn_port", 5568)));

        // Mapping MIDI persistente (VS-03.9): carga si existe, default si no.
        mapping_path_ = data_dir / "midi_mapping.json";
        if (std::filesystem::exists(mapping_path_)) {
            auto loaded = ohs::midi::load_mapping_json(mapping_path_);
            if (loaded.has_value()) {
                midi_.set_bindings(*loaded);
            }
        } else {
            (void)ohs::midi::save_mapping_json(midi_.bindings(), mapping_path_);
        }

        service_.set_volume(static_cast<float>(config_->Read("audio/volume", 100)) / 100.0F);
        service_.set_channel_gain(0, static_cast<float>(config_->Read("audio/fader_a", 100)) / 100.0F);
        service_.set_channel_gain(1, static_cast<float>(config_->Read("audio/fader_b", 100)) / 100.0F);
        service_.set_crossfader(static_cast<float>(config_->Read("audio/crossfader", 50)) / 100.0F);
        service_.set_limiter_enabled(config_->Read("audio/limiter", 1) != 0);
        for (int deck_index = 0; deck_index < 2; ++deck_index) {
            const wxString deck_key = deck_index == 1 ? "b" : "a";
            for (int band = 0; band < ohs::dsp::ThreeBandEq::kBandCount; ++band) {
                service_.set_eq_gain(
                    deck_index, band,
                    static_cast<float>(config_->Read(wxString::Format("audio/eq_%s%d", deck_key, band), 100))
                        / 100.0F);
            }
        }

        bool selection_fell_back = false;
        auto devices = engine_.list_devices();
        if (devices.has_value()) {
            const wxString saved = config_->Read("audio/output_device_id", wxString());
            const auto resolution =
                ohs::audio::resolve_selected_device(saved.ToStdString(wxConvUTF8), *devices);
            selection_fell_back = resolution.fell_back;
            if (resolution.device != nullptr) {
                (void)engine_.open_output(resolution.device->backend_id);
            }
        }

        auto* frame = new ohs::ui::MainFrame(engine_, service_, *library_, midi_, mapping_path_, *config_,
                                             selection_fell_back, *lighting_);
        frame->Show(true);
        return true;
    }

    int OnExit() override
    {
        app_logger.info("aplicación apagada");
        app_logger.stop();
        (void)engine_.shutdown();
        return wxApp::OnExit();
    }

private:
    ohs::audio::AudioEngine engine_;
    ohs::app::PlaybackService service_{engine_};
    std::unique_ptr<ohs::library::LibraryManager> library_;
    std::unique_ptr<ohs::app::LightingService> lighting_;
    ohs::midi::MidiEngine midi_;
    std::filesystem::path mapping_path_;
    std::unique_ptr<wxFileConfig> config_;
};

} // namespace

wxIMPLEMENT_APP(App);
