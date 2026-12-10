#include <wx/wx.h>

#include <ohs/audio/audio_engine.hpp>
#include <ohs/version.hpp>

namespace {

class Frame final : public wxFrame
{
public:
    explicit Frame(ohs::audio::AudioEngine& engine)
        : wxFrame(nullptr, wxID_ANY, wxString(ohs::app_title()))
        , engine_(engine)
    {
        auto* panel = new wxPanel(this);
        auto* sizer = new wxBoxSizer(wxVERTICAL);

        device_list_ = new wxListBox(panel, wxID_ANY);
        auto* refresh_button = new wxButton(panel, wxID_ANY, "&Actualizar");
        refresh_button->Bind(wxEVT_BUTTON, [this](auto&) { RefreshDevices(); });

        sizer->Add(device_list_, 1, wxEXPAND | wxALL, 8);
        sizer->Add(refresh_button, 0, wxALIGN_RIGHT | wxALL, 8);
        panel->SetSizer(sizer);

        RefreshDevices();
    }

private:
    void RefreshDevices()
    {
        device_list_->Clear();
        auto devices = engine_.list_devices();
        if (!devices.has_value()) {
            wxMessageBox("No se pudieron consultar los dispositivos de audio.",
                         wxString(ohs::app_title()), wxOK | wxICON_ERROR);
            return;
        }
        for (const auto& device : *devices) {
            wxString label = wxString::FromUTF8(device.name);
            if (device.is_default) {
                label += "  (predeterminado)";
            }
            device_list_->Append(label);
        }
    }

    ohs::audio::AudioEngine& engine_;
    wxListBox* device_list_ = nullptr;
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
        auto* frame = new Frame(engine_);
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
};

} // namespace

wxIMPLEMENT_APP(App);
