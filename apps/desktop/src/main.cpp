#include <wx/fileconf.h>
#include <wx/stdpaths.h>
#include <wx/wx.h>

#include <ohs/audio/audio_engine.hpp>
#include <ohs/audio/device_selection.hpp>
#include <ohs/version.hpp>

namespace {

class Frame final : public wxFrame
{
public:
    Frame(ohs::audio::AudioEngine& engine, wxFileConfig& config, bool selection_fell_back)
        : wxFrame(nullptr, wxID_ANY, wxString(ohs::app_title()))
        , engine_(engine)
        , config_(config)
    {
        auto* panel = new wxPanel(this);
        auto* sizer = new wxBoxSizer(wxVERTICAL);

        device_list_ = new wxListBox(panel, wxID_ANY);
        auto* refresh_button = new wxButton(panel, wxID_ANY, "&Actualizar");
        auto* use_button = new wxButton(panel, wxID_ANY, "&Usar dispositivo");
        status_ = new wxStaticText(panel, wxID_ANY, wxString());

        refresh_button->Bind(wxEVT_BUTTON, [this](auto&) { RefreshDevices(); });
        use_button->Bind(wxEVT_BUTTON, [this](auto&) { UseSelectedDevice(); });

        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        buttons->Add(use_button, 0, wxRIGHT, 8);
        buttons->Add(refresh_button, 0);

        sizer->Add(device_list_, 1, wxEXPAND | wxALL, 8);
        sizer->Add(buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        sizer->Add(status_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        panel->SetSizer(sizer);

        RefreshDevices();
        UpdateStatus(selection_fell_back);
    }

private:
    void RefreshDevices()
    {
        device_list_->Clear();
        devices_.clear();
        auto devices = engine_.list_devices();
        if (!devices.has_value()) {
            wxMessageBox("No se pudieron consultar los dispositivos de audio.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        devices_ = std::move(*devices);
        for (const auto& device : devices_) {
            wxString label = wxString::FromUTF8(device.name);
            if (device.is_default) {
                label += "  (predeterminado)";
            }
            device_list_->Append(label);
        }
    }

    void UseSelectedDevice()
    {
        const int selection = device_list_->GetSelection();
        if (selection == wxNOT_FOUND || selection >= static_cast<int>(devices_.size())) {
            wxMessageBox("Selecciona primero un dispositivo de la lista.",
                         wxString(ohs::app_title()), wxOK | wxICON_INFORMATION);
            return;
        }
        const ohs::audio::AudioDeviceInfo& device = devices_[static_cast<size_t>(selection)];
        if (auto result = engine_.open_output(device.backend_id); !result.has_value()) {
            wxMessageBox("No se pudo abrir el dispositivo seleccionado.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        config_.Write("audio/output_device_id", wxString(device.backend_id));
        config_.Flush();
        UpdateStatus(false);
    }

    void UpdateStatus(bool fell_back)
    {
        if (auto active = engine_.active_device(); active.has_value()) {
            wxString text = "Salida activa: " + wxString::FromUTF8(active->name);
            if (fell_back) {
                text += "  (dispositivo guardado no disponible; usando predeterminado)";
            }
            status_->SetLabel(text);
        } else {
            status_->SetLabel("Sin salida abierta");
        }
    }

    ohs::audio::AudioEngine& engine_;
    wxFileConfig& config_;
    wxListBox* device_list_ = nullptr;
    wxStaticText* status_ = nullptr;
    std::vector<ohs::audio::AudioDeviceInfo> devices_;
};

class App final : public wxApp
{
public:
    bool OnInit() override
    {
        if (auto result = engine_.init(); !result.has_value()) {
            wxMessageBox("No se pudo inicializar el motor de audio.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return false;
        }

        config_ = std::make_unique<wxFileConfig>(
            "ohs-audio-manager", "OHS", wxStandardPaths::Get().GetUserConfigDir() + "/ohs-audio-manager.conf");

        bool selection_fell_back = false;
        auto devices = engine_.list_devices();
        if (devices.has_value()) {
            const wxString saved = config_->Read("audio/output_device_id", wxString());
            const auto resolution =
                ohs::audio::resolve_selected_device(saved.ToStdString(), *devices);
            selection_fell_back = resolution.fell_back;
            if (resolution.device != nullptr) {
                (void)engine_.open_output(resolution.device->backend_id);
            }
        }

        auto* frame = new Frame(engine_, *config_, selection_fell_back);
        frame->Show(true);
        return true;
    }

    int OnExit() override
    {
        (void)engine_.shutdown();
        return wxApp::OnExit();
    }

private:
    ohs::audio::AudioEngine engine_;
    std::unique_ptr<wxFileConfig> config_;
};

} // namespace

wxIMPLEMENT_APP(App);
