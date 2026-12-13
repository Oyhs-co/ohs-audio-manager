#include "mixer_panel.hpp"

#include <wx/fileconf.h>

#include <algorithm>

namespace ohs::ui {

namespace {

// Ganancia [0,1] a porcentaje entero para sliders.
int PercentFromGain(float gain)
{
    return static_cast<int>(gain * 100.0F + 0.5F);
}

// Umbral de clipping del master (VS-07.2): cerca del techo del limitador (0.95)
// se considera saturación en la práctica.
constexpr float kClipThreshold = 0.995F;

} // namespace

MixerPanel::MixerPanel(wxWindow* parent, ohs::app::PlaybackService& service, wxFileConfig& config)
    : wxPanel(parent, wxID_ANY)
    , service_(service)
    , config_(config)
{
    auto* root = new wxBoxSizer(wxVERTICAL);
    root->Add(new wxStaticText(this, wxID_ANY, "Mixer"), 0, wxBOTTOM, 4);

    auto* volume_row = new wxBoxSizer(wxHORIZONTAL);
    volume_row->Add(new wxStaticText(this, wxID_ANY, "Volumen:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    volume_slider_ = new wxSlider(this, wxID_ANY, PercentFromGain(service_.volume()), 0, 100);
    volume_slider_->Bind(wxEVT_SLIDER, [this](auto&) { OnVolumeChanged(); });
    volume_row->Add(volume_slider_, 1, wxALIGN_CENTRE_VERTICAL);
    volume_label_ = new wxStaticText(this, wxID_ANY, wxString::Format("%d%%", volume_slider_->GetValue()));
    volume_row->Add(volume_label_, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, 4);
    root->Add(volume_row, 0, wxEXPAND | wxBOTTOM, 6);

    // Bus cue lógico (VS-02.7): preescucha pre-fader por deck (sin selector global).
    auto* cue_row = new wxBoxSizer(wxHORIZONTAL);
    cue_a_ = new wxCheckBox(this, wxID_ANY, "Cue A (preescucha)");
    cue_a_->SetValue(service_.channel_cue(0));
    cue_a_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnCueChanged(0, cue_a_); });
    cue_row->Add(cue_a_, 0, wxRIGHT, 12);
    cue_b_ = new wxCheckBox(this, wxID_ANY, "Cue B (preescucha)");
    cue_b_->SetValue(service_.channel_cue(1));
    cue_b_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnCueChanged(1, cue_b_); });
    cue_row->Add(cue_b_, 0);
    root->Add(cue_row, 0, wxBOTTOM, 6);

    // Faders y crossfader (VS-02.4/02.5): sección avanzada que el modo evento oculta.
    faders_section_ = new wxBoxSizer(wxVERTICAL);
    auto* fader_row = new wxBoxSizer(wxHORIZONTAL);
    fader_row->Add(new wxStaticText(this, wxID_ANY, "A"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    fader_a_ = new wxSlider(this, wxID_ANY, PercentFromGain(service_.channel_gain(0)), 0, 100);
    fader_a_->Bind(wxEVT_SLIDER, [this](auto&) { OnFaderChanged(0, fader_a_); });
    fader_row->Add(fader_a_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
    fader_row->Add(new wxStaticText(this, wxID_ANY, "B"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    fader_b_ = new wxSlider(this, wxID_ANY, PercentFromGain(service_.channel_gain(1)), 0, 100);
    fader_b_->Bind(wxEVT_SLIDER, [this](auto&) { OnFaderChanged(1, fader_b_); });
    fader_row->Add(fader_b_, 1, wxALIGN_CENTRE_VERTICAL);
    faders_section_->Add(fader_row, 0, wxEXPAND | wxBOTTOM, 6);

    auto* cross_row = new wxBoxSizer(wxHORIZONTAL);
    cross_row->Add(new wxStaticText(this, wxID_ANY, "A"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    crossfader_ = new wxSlider(this, wxID_ANY, PercentFromGain(service_.crossfader_position()), 0, 100);
    crossfader_->Bind(wxEVT_SLIDER, [this](auto&) { OnCrossfaderChanged(); });
    cross_row->Add(crossfader_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
    cross_row->Add(new wxStaticText(this, wxID_ANY, "B"), 0, wxALIGN_CENTRE_VERTICAL);
    faders_section_->Add(cross_row, 0, wxEXPAND);
    root->Add(faders_section_, 0, wxEXPAND | wxBOTTOM, 6);

    // Medidores L/R del master y del bus cue (VS-01.8/02.7).
    auto* left_row = new wxBoxSizer(wxHORIZONTAL);
    left_row->Add(new wxStaticText(this, wxID_ANY, "L"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    level_left_ = new wxGauge(this, wxID_ANY, 100);
    left_row->Add(level_left_, 1, wxALIGN_CENTRE_VERTICAL);
    root->Add(left_row, 0, wxEXPAND | wxBOTTOM, 2);

    auto* right_row = new wxBoxSizer(wxHORIZONTAL);
    right_row->Add(new wxStaticText(this, wxID_ANY, "R"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    level_right_ = new wxGauge(this, wxID_ANY, 100);
    right_row->Add(level_right_, 1, wxALIGN_CENTRE_VERTICAL);
    root->Add(right_row, 0, wxEXPAND | wxBOTTOM, 6);

    // Indicador de clipping del master (VS-07.2): fuera de faders_section_ para
    // seguir visible en modo evento.
    clip_label_ = new wxStaticText(this, wxID_ANY, wxString());
    clip_label_->SetForegroundColour(*wxRED);
    root->Add(clip_label_, 0, wxBOTTOM, 4);

    auto* cue_left_row = new wxBoxSizer(wxHORIZONTAL);
    cue_left_row->Add(new wxStaticText(this, wxID_ANY, "Cue L"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    cue_level_left_ = new wxGauge(this, wxID_ANY, 100);
    cue_left_row->Add(cue_level_left_, 1, wxALIGN_CENTRE_VERTICAL);
    root->Add(cue_left_row, 0, wxEXPAND | wxBOTTOM, 2);

    auto* cue_right_row = new wxBoxSizer(wxHORIZONTAL);
    cue_right_row->Add(new wxStaticText(this, wxID_ANY, "Cue R"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    cue_level_right_ = new wxGauge(this, wxID_ANY, 100);
    cue_right_row->Add(cue_level_right_, 1, wxALIGN_CENTRE_VERTICAL);
    root->Add(cue_right_row, 0, wxEXPAND | wxBOTTOM, 6);

    // Limitador de seguridad del master (VS-02.8): on por defecto, techo fijo.
    limiter_ = new wxCheckBox(this, wxID_ANY, "Limitador de seguridad (master)");
    limiter_->SetValue(service_.limiter_enabled());
    limiter_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnLimiterChanged(); });
    root->Add(limiter_, 0, wxBOTTOM, 2);

    SetSizer(root);
}

void MixerPanel::RefreshMeters()
{
    // Los niveles de cualquier snapshot son del bus master/cue (no del deck):
    // basta leer uno; se usa el deck A.
    const auto view = service_.snapshot(0);

    // Suavizado visual del medidor: decaimiento en la presentación, no en el motor.
    const int target_left = static_cast<int>(view.level_left * 100.0F + 0.5F);
    const int target_right = static_cast<int>(view.level_right * 100.0F + 0.5F);
    level_left_->SetValue(std::max(target_left, level_left_->GetValue() * 7 / 10));
    level_right_->SetValue(std::max(target_right, level_right_->GetValue() * 7 / 10));

    // CLIP (VS-07.2): sigue el nivel crudo (sin decaimiento) y se apaga al bajar;
    // el suavizado de las barras no se ve afectado.
    const bool clipping = view.level_left >= kClipThreshold || view.level_right >= kClipThreshold;
    if (clipping != clip_active_) {
        clip_active_ = clipping;
        clip_label_->SetLabel(clipping ? wxString::FromUTF8("CLIP") : wxString());
    }

    // El nivel del bus cue se mostraba como texto; ahora como barras sin suavizado.
    cue_level_left_->SetValue(static_cast<int>(view.cue_level_left * 100.0F + 0.5F));
    cue_level_right_->SetValue(static_cast<int>(view.cue_level_right * 100.0F + 0.5F));
}

void MixerPanel::SetEventMode(const bool simplified)
{
    GetSizer()->Show(faders_section_, !simplified);
    GetSizer()->Layout();
}

void MixerPanel::OnVolumeChanged()
{
    const int percent = volume_slider_->GetValue();
    service_.set_volume(static_cast<float>(percent) / 100.0F);
    volume_label_->SetLabel(wxString::Format("%d%%", percent));
    config_.Write("audio/volume", percent);
    config_.Flush();
}

void MixerPanel::OnFaderChanged(const int deck_index, wxSlider* slider)
{
    const int percent = slider->GetValue();
    service_.set_channel_gain(deck_index, static_cast<float>(percent) / 100.0F);
    const wxString key = deck_index == 1 ? "audio/fader_b" : "audio/fader_a";
    config_.Write(key, percent);
    config_.Flush();
}

void MixerPanel::OnCrossfaderChanged()
{
    const int percent = crossfader_->GetValue();
    service_.set_crossfader(static_cast<float>(percent) / 100.0F);
    config_.Write("audio/crossfader", percent);
    config_.Flush();
}

void MixerPanel::OnCueChanged(const int deck_index, wxCheckBox* checkbox)
{
    service_.set_channel_cue(deck_index, checkbox->GetValue());
}

void MixerPanel::OnLimiterChanged()
{
    service_.set_limiter_enabled(limiter_->GetValue());
    config_.Write("audio/limiter", limiter_->GetValue() ? 1 : 0);
    config_.Flush();
}

} // namespace ohs::ui
