#include "deck_panel.hpp"

#include "theme.hpp"
#include "themed_button.hpp"
#include "themed_slider.hpp"
#include "transport_button.hpp"
#include "waveform_panel.hpp"

#include <wx/fileconf.h>

#include <ohs/version.hpp>

#include <algorithm>

namespace ohs::ui {

namespace {

// Ganancia [0,1] a porcentaje entero para las claves persistentes de EQ.
int PercentFromGain(const double gain)
{
    return static_cast<int>(gain * 100.0 + 0.5);
}

wxString FormatTime(double seconds)
{
    const int total = static_cast<int>(seconds + 0.5);
    return wxString::Format("%02d:%02d", total / 60, total % 60);
}

} // namespace

DeckPanel::DeckPanel(wxWindow* parent, ohs::app::PlaybackService& service, ohs::library::LibraryManager& library,
                     wxFileConfig& config, const int deck_index)
    : wxPanel(parent, wxID_ANY)
    , service_(service)
    , library_(library)
    , config_(config)
    , deck_index_(deck_index)
{
    BuildUi();
    StartWorkers();
}

// Workers persistentes (VS-07.3/07.4): un hilo por análisis vive mientras el
// panel y procesa siempre el trabajo más reciente de su cola (tamaño 1), así
// los cambios rápidos de pista nunca hacen join en el hilo de UI. La
// publicación por CallAfter se descarta si la pista analizada ya no es la
// cargada en el deck (un worker atrasado no pisa los datos de la pista nueva).
void DeckPanel::StartWorkers()
{
    waveform_worker_ = std::jthread([this](const std::stop_token stop) {
        for (;;) {
            std::unique_lock lock(wave_mutex_);
            wave_cv_.wait(lock, stop, [this] { return wave_job_.has_value(); });
            if (stop.stop_requested() || !wave_job_.has_value()) {
                return;
            }
            auto job = std::move(*wave_job_);
            wave_job_.reset();
            lock.unlock();
            auto audio = ohs::audio::load_audio_file(job.path);
            if (!audio.has_value()) {
                continue;
            }
            auto buckets = ohs::audio::compute_waveform(*audio, 1200);
            (void)library_.store_waveform(job.track_id, buckets);
            CallAfter([this, track_id = job.track_id, buckets = std::move(buckets)]() mutable {
                const auto current = library_.track_id_by_path(service_.loaded_track_path(deck_index_));
                if (current.has_value() && *current == track_id) {
                    waveform_data_ = std::move(buckets);
                    UpdateWaveform();
                }
            });
        }
    });

    bpm_worker_ = std::jthread([this](const std::stop_token stop) {
        for (;;) {
            std::unique_lock lock(bpm_mutex_);
            bpm_cv_.wait(lock, stop, [this] { return bpm_job_.has_value(); });
            if (stop.stop_requested() || !bpm_job_.has_value()) {
                return;
            }
            auto job = std::move(*bpm_job_);
            bpm_job_.reset();
            lock.unlock();
            const auto audio = ohs::audio::load_audio_file(job.path);
            if (!audio.has_value()) {
                continue;
            }
            const auto beat = ohs::audio::estimate_bpm(*audio);
            if (beat.bpm <= 0.0) {
                continue;
            }
            (void)library_.store_bpm(job.track_id, {beat.bpm, beat.first_beat_offset});
            CallAfter([this, track_id = job.track_id, bpm = beat.bpm] {
                // El campo muestra el valor persistido y solo si la pista sigue cargada.
                const auto current = library_.track_id_by_path(service_.loaded_track_path(deck_index_));
                if (current.has_value() && *current == track_id) {
                    bpm_ctrl_->SetValue(wxString::Format("%.1f", bpm));
                }
            });
        }
    });
}

void DeckPanel::BuildUi()
{
    const auto role = deck_index_ == 1 ? DeckRole::kB : DeckRole::kA;
    const Theme& theme = kDefaultTheme;

    // Etapa 1 (VS-08.5): contenedor del deck con el tema; la identidad visual
    // es el acento del deck (A azul / B naranja) en título y cabecera.
    ApplyTheme(this, theme.surface_bg, theme.text_primary);
    content_ = new wxBoxSizer(wxVERTICAL);

    auto make_label = [this, &theme](const wxString& text, const std::uint32_t color) {
        auto* label = new wxStaticText(this, wxID_ANY, text);
        label->SetForegroundColour(Theme::Color(color));
        label->SetFont(theme.BaseFont(*this));
        return label;
    };

    auto* deck_title = make_label(wxString::Format("Deck %c", Letter()), theme.Accent(role));
    deck_title->SetFont(Theme::Font(theme.text_size_large, *this, wxFONTWEIGHT_BOLD));
    content_->Add(deck_title, 0, wxBOTTOM, 2);

    // Línea de acento del deck: identidad visual sin recursos de terceros.
    auto* accent_line = new wxPanel(this, wxID_ANY);
    accent_line->SetBackgroundColour(Theme::Color(theme.Accent(role)));
    accent_line->SetMinSize(wxSize(-1, Theme::Dips(*this, 2)));
    content_->Add(accent_line, 0, wxEXPAND | wxBOTTOM, Theme::Dips(*this, theme.spacing_s));

    track_label_ = make_label(wxString(), theme.text_primary);
    content_->Add(track_label_, 0, wxBOTTOM, 2);
    status_label_ = make_label(wxString(), theme.text_secondary);
    content_->Add(status_label_, 0, wxBOTTOM, 2);
    time_label_ = make_label(wxString(), theme.text_secondary);
    content_->Add(time_label_, 0, wxBOTTOM, 6);

    // Transporte temático (etapa 8): iconos play/pausa/stop sobre ThemedButton;
    // emiten wxEVT_BUTTON, así que los Binds no cambian.
    auto* transport = new wxBoxSizer(wxHORIZONTAL);
    play_button_ = new TransportButton(this, TransportButton::Symbol::kPlay, "&Reproducir");
    play_button_->Enable(false);
    play_button_->Bind(wxEVT_BUTTON, [this](auto&) { OnPlay(); });
    pause_button_ = new TransportButton(this, TransportButton::Symbol::kPause, "&Pausar");
    pause_button_->Enable(false);
    pause_button_->Bind(wxEVT_BUTTON, [this](auto&) { OnPauseOrResume(); });
    stop_button_ = new TransportButton(this, TransportButton::Symbol::kStop, "&Detener");
    stop_button_->Enable(false);
    stop_button_->Bind(wxEVT_BUTTON, [this](auto&) { OnStop(); });
    transport->Add(play_button_, 0, wxRIGHT, 4);
    transport->Add(pause_button_, 0, wxRIGHT, 4);
    transport->Add(stop_button_, 0);
    content_->Add(transport, 0, wxBOTTOM, 6);

    // La altura útil nace del contenido: la waveform puede crecer, pero siempre
    // conserva una superficie visible sin regalarle dos tercios del deck.
    waveform_ = new WaveformPanel(this, role);
    waveform_->SetMinSize(Theme::Dips(*this, wxSize(64, 88)));
    content_->Add(waveform_, 1, wxEXPAND | wxBOTTOM, 6);

    bpm_row_ = new wxBoxSizer(wxHORIZONTAL);
    bpm_row_->Add(make_label("BPM:", theme.text_secondary), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    bpm_ctrl_ = new wxTextCtrl(this, wxID_ANY, wxString());
    bpm_row_->Add(bpm_ctrl_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 6);
    auto* set_bpm_button = new ThemedButton(this, "&Fijar BPM");
    set_bpm_button->Bind(wxEVT_BUTTON, [this](auto&) { OnSetBpm(); });
    bpm_row_->Add(set_bpm_button, 0, wxALIGN_CENTRE_VERTICAL);
    content_->Add(bpm_row_, 0, wxBOTTOM, 6);

    // EQ de tres bandas de este deck (VS-02.6/08.5): valores normalizados
    // [0,1], acento del deck y eventos wxEVT_SLIDER como los controles nativos.
    eq_row_ = new wxBoxSizer(wxHORIZONTAL);
    const wxString eq_labels[] = {"Graves:", "Medios:", "Agudos:"};
    for (int band = 0; band < ohs::dsp::ThreeBandEq::kBandCount; ++band) {
        eq_row_->Add(make_label(eq_labels[band], theme.text_secondary), 0,
                     wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
        auto*& slider = eq_sliders_[static_cast<size_t>(band)];
        slider = new ThemedSlider(this, ThemedSlider::Orientation::kHorizontal, wxID_ANY,
                                  wxDefaultPosition, wxDefaultSize, theme, role);
        slider->SetAccessibleLabel(wxString::Format("EQ %s deck %c", eq_labels[band], Letter()));
        slider->SetValue(service_.eq_gain(deck_index_, band));
        slider->Bind(wxEVT_SLIDER, [this, band](auto&) { OnEqChanged(band); });
        eq_row_->Add(slider, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
    }
    content_->Add(eq_row_, 0, wxEXPAND | wxBOTTOM, 6);

    // Cues y loops de la pista cargada en este deck (VS-03.4).
    cues_section_ = new wxBoxSizer(wxVERTICAL);
    auto* cue_buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* mark_cue_button = new ThemedButton(this, wxString::FromUTF8("Marcar cue aqu&í"));
    auto* mark_loop_button = new ThemedButton(this, "Marcar &loop de 8s");
    mark_cue_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMarkCue(); });
    mark_loop_button->Bind(wxEVT_BUTTON, [this](auto&) { OnMarkLoop(); });
    cue_buttons->Add(mark_cue_button, 0, wxRIGHT, 8);
    cue_buttons->Add(mark_loop_button, 0);
    cues_section_->Add(cue_buttons, 0, wxBOTTOM, 4);
    cues_section_->Add(make_label("Cues y loops:", theme.text_secondary), 0, wxBOTTOM, 2);
    cue_list_ = new wxListBox(this, wxID_ANY);
    cue_list_->SetMinSize(Theme::Dips(*this, wxSize(-1, 56)));
    cues_section_->Add(cue_list_, 0, wxEXPAND);
    content_->Add(cues_section_, 0, wxEXPAND | wxBOTTOM, 2);

    SetSizer(content_);
    ApplyThemeTree(this, theme.surface_bg, theme.text_primary);

    // El helper unifica los textos nativos; se restauran después los roles del
    // deck para no perder el acento ni la jerarquía primaria/secundaria.
    for (auto* child : GetChildren()) {
        if (auto* label = dynamic_cast<wxStaticText*>(child); label != nullptr) {
            label->SetForegroundColour(Theme::Color(theme.text_secondary));
        }
    }
    deck_title->SetForegroundColour(Theme::Color(theme.Accent(role)));
    deck_title->SetFont(Theme::Font(theme.text_size_large, *this, wxFONTWEIGHT_BOLD));
    track_label_->SetForegroundColour(Theme::Color(theme.text_primary));
    accent_line->SetBackgroundColour(Theme::Color(theme.Accent(role)));
}

void DeckPanel::RefreshStatus()
{
    const auto view = service_.snapshot(deck_index_);
    track_label_->SetLabel(wxString::FromUTF8(view.track_name));

    wxString status;
    switch (view.status) {
    case ohs::audio::PlaybackStatus::playing:
        status = wxString::FromUTF8("Reproduciendo");
        break;
    case ohs::audio::PlaybackStatus::paused:
        status = wxString::FromUTF8("En pausa");
        break;
    case ohs::audio::PlaybackStatus::finished:
        status = service_.has_track(deck_index_) ? wxString::FromUTF8("Reproducción finalizada") : wxString();
        break;
    case ohs::audio::PlaybackStatus::idle:
        status = service_.has_track(deck_index_) ? wxString::FromUTF8("Detenido")
                                                 : wxString::FromUTF8("Sin pista");
        break;
    }
    status_label_->SetLabel(status);

    // Tiempo transcurrido / total / restante (VS-07.4 ola 1: datos ya disponibles).
    if (service_.has_track(deck_index_)) {
        const int elapsed = static_cast<int>(view.position_seconds + 0.5);
        const int remaining = std::max(0, static_cast<int>(view.duration_seconds - view.position_seconds + 0.5));
        time_label_->SetLabel(FormatTime(view.position_seconds) + " / " + FormatTime(view.duration_seconds)
                              + wxString::Format("  (-%02d:%02d)", remaining / 60, remaining % 60));
    } else {
        time_label_->SetLabel(wxString());
    }

    // Playhead (VS-07.4): consumidor del contrato de WaveformPanel (normalizado
    // [0,1]; valor < 0 lo oculta).
    if (service_.has_track(deck_index_) && view.duration_seconds > 0.0) {
        waveform_->SetPlayhead(view.position_seconds / view.duration_seconds);
    } else {
        waveform_->SetPlayhead(-1.0);
    }

    // Pausar/Reanudar: glifo y nombre accesible; solo al cambiar (el sondeo es
    // de 50 ms y el SetLabel temático repinta).
    const bool paused = view.status == ohs::audio::PlaybackStatus::paused;
    const wxString pause_label =
        paused ? wxString::FromUTF8("&Reanudar") : wxString::FromUTF8("&Pausar");
    if (pause_button_->GetLabel() != pause_label) {
        pause_button_->SetLabel(pause_label);
        pause_button_->SetSymbol(paused ? TransportButton::Symbol::kPlay
                                        : TransportButton::Symbol::kPause);
        pause_button_->SetToolTip(wxControl::GetLabelText(pause_label));
    }
    play_button_->Enable(service_.has_track(deck_index_));
    pause_button_->Enable(view.status == ohs::audio::PlaybackStatus::playing
                          || view.status == ohs::audio::PlaybackStatus::paused);
    stop_button_->Enable(view.status != ohs::audio::PlaybackStatus::idle);
}

void DeckPanel::LoadTrack(std::filesystem::path path, wxString display_name)
{
    if (loading_.load()) {
        return;
    }
    loading_.store(true);
    // Worker: la decodificación corre fuera del hilo de UI; CallAfter publica el
    // resultado de forma thread-safe y el evento se descarta si la ventana murió.
    load_thread_ = std::jthread([this, path = std::move(path), name = std::move(display_name)]() mutable {
        // El nombre viaja como UTF-8 al servicio (VS-07.1).
        auto result = service_.load(path, name.ToStdString(wxConvUTF8), deck_index_);
        CallAfter([this, name, result = std::move(result)]() mutable {
            OnFileLoaded(name, std::move(result));
        });
    });
}

void DeckPanel::OnFileLoaded(const wxString& name, std::expected<void, ohs::audio::LoadError>&& result)
{
    loading_.store(false);
    if (!result.has_value()) {
        const wxString message = result.error() == ohs::audio::LoadError::file_not_found
                                     ? wxString::FromUTF8("Archivo no encontrado.")
                                     : wxString::FromUTF8("No se pudo decodificar el archivo (corrupto o no soportado).");
        wxMessageBox(message, wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    track_label_->SetLabel(name);
    RefreshCueList();
    EnsureWaveform();
    EnsureBpm();
}

void DeckPanel::OnPlay()
{
    if (auto result = service_.play(deck_index_); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo iniciar la reproducción."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
    }
}

void DeckPanel::OnPauseOrResume()
{
    const auto status = service_.snapshot(deck_index_).status;
    auto result = status == ohs::audio::PlaybackStatus::paused ? service_.resume(deck_index_)
                                                               : service_.pause(deck_index_);
    if (!result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo cambiar el estado de reproducción."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
    }
}

void DeckPanel::OnStop()
{
    if (auto result = service_.stop(deck_index_); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo detener la reproducción."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
    }
}

void DeckPanel::OnEqChanged(const int band)
{
    const double gain = eq_sliders_[static_cast<size_t>(band)]->GetValue();
    service_.set_eq_gain(deck_index_, band, static_cast<float>(gain));
    const wxString key =
        wxString::Format("audio/eq_%s%d", deck_index_ == 1 ? "b" : "a", band);
    config_.Write(key, PercentFromGain(gain));
    config_.Flush();
}

void DeckPanel::EnsureWaveform()
{
    const std::filesystem::path path = service_.loaded_track_path(deck_index_);
    if (path.empty()) {
        waveform_data_.reset();
        UpdateWaveform();
        return;
    }
    const auto track_id = library_.track_id_by_path(path);
    if (!track_id.has_value()) {
        return; // pista fuera de la biblioteca: sin waveform
    }
    const auto cached = library_.waveform(*track_id);
    if (cached.has_value() && cached->has_value()) {
        waveform_data_ = std::move(**cached);
        UpdateWaveform();
        return;
    }
    // Encola y deja que el worker persistente procese el trabajo más reciente:
    // nunca se reasigna un jthread en marcha (antes: join en UI, VS-07.3).
    {
        std::lock_guard lock(wave_mutex_);
        wave_job_ = TrackJob{path, *track_id};
    }
    wave_cv_.notify_one();
}

void DeckPanel::UpdateWaveform()
{
    waveform_->SetBuckets(waveform_data_.has_value() ? *waveform_data_ : std::vector<float>{});
}

void DeckPanel::EnsureBpm()
{
    const std::filesystem::path path = service_.loaded_track_path(deck_index_);
    if (path.empty()) {
        bpm_ctrl_->SetValue("");
        return;
    }
    const auto track_id = library_.track_id_by_path(path);
    if (!track_id.has_value()) {
        bpm_ctrl_->SetValue("");
        return;
    }
    const auto info = library_.bpm_info(*track_id);
    if (info.has_value() && info->has_value()) {
        bpm_ctrl_->SetValue(wxString::Format("%.1f", (*info)->bpm));
        return;
    }
    // Encola en el worker persistente (mismo patrón que EnsureWaveform).
    {
        std::lock_guard lock(bpm_mutex_);
        bpm_job_ = TrackJob{path, *track_id};
    }
    bpm_cv_.notify_one();
}

void DeckPanel::OnSetBpm()
{
    const std::filesystem::path path = service_.loaded_track_path(deck_index_);
    if (path.empty()) {
        return;
    }
    const auto track_id = library_.track_id_by_path(path);
    if (!track_id.has_value()) {
        return;
    }
    double bpm = 0.0;
    if (!bpm_ctrl_->GetValue().Trim().ToDouble(&bpm) || bpm <= 0.0) {
        wxMessageBox(wxString::FromUTF8("Introduce un BPM válido (mayor que cero)."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    (void)library_.store_bpm(*track_id, {bpm, 0.0});
    bpm_ctrl_->SetValue(wxString::Format("%.1f", bpm));
    status_label_->SetLabel(wxString::Format("BPM fijado: %.1f", bpm));
}

void DeckPanel::RefreshCueList()
{
    cue_list_->Clear();
    cue_track_id_.reset();
    const std::filesystem::path path = service_.loaded_track_path(deck_index_);
    if (path.empty()) {
        return;
    }
    const auto track_id = library_.track_id_by_path(path);
    if (!track_id.has_value()) {
        return; // la pista cargada no proviene de la biblioteca
    }
    cue_track_id_ = *track_id;
    const auto cues = library_.cue_points(*cue_track_id_);
    if (!cues.has_value()) {
        return;
    }
    for (const auto& cue : *cues) {
        const int total = static_cast<int>(cue.position_seconds + 0.5);
        cue_list_->Append(wxString::Format("%02d:%02d  %s", total / 60, total % 60,
                                           wxString::FromUTF8(cue.name)));
    }
    // Los loops también son estado visible del deck (VS-07.4); misma lista.
    const auto loops = library_.loops(*cue_track_id_);
    if (loops.has_value()) {
        for (const auto& loop : *loops) {
            const int start = static_cast<int>(loop.start_seconds + 0.5);
            const int end = static_cast<int>(loop.end_seconds + 0.5);
            cue_list_->Append(wxString::Format("Loop %02d:%02d-%02d:%02d  %s", start / 60,
                                               start % 60, end / 60, end % 60,
                                               wxString::FromUTF8(loop.name)));
        }
    }
}

void DeckPanel::OnMarkCue()
{
    if (!cue_track_id_.has_value()) {
        wxMessageBox(wxString::FromUTF8("Carga una pista de la biblioteca en el deck para marcar cues."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_INFORMATION);
        return;
    }
    const double position = service_.snapshot(deck_index_).position_seconds;
    if (auto result = library_.add_cue_point(*cue_track_id_, position, ""); !result.has_value()) {
        wxMessageBox(wxString::FromUTF8("No se pudo marcar el cue (posición fuera de la pista)."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    RefreshCueList();
}

void DeckPanel::OnMarkLoop()
{
    if (!cue_track_id_.has_value()) {
        wxMessageBox(wxString::FromUTF8("Carga una pista de la biblioteca en el deck para marcar loops."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_INFORMATION);
        return;
    }
    const double start = service_.snapshot(deck_index_).position_seconds;
    if (auto result = library_.add_loop(*cue_track_id_, start, start + 8.0, "");
        !result.has_value()) {
        wxMessageBox(result.error() == ohs::library::LibraryError::out_of_range
                         ? wxString::FromUTF8("El loop se sale de la pista.")
                         : wxString::FromUTF8("No se pudo marcar el loop."),
                     wxString::FromUTF8(ohs::app_title().c_str()), wxOK | wxICON_ERROR);
        return;
    }
    RefreshCueList();
}

void DeckPanel::SetEventMode(const bool simplified)
{
    // Referencias nombradas (VS-07.2): oculta lo avanzado; la identidad, pista,
    // estado, tiempos y transporte siguen visibles en modo evento (VS-05.4).
    content_->Show(waveform_, !simplified);
    waveform_->Show(!simplified); // doble seguro: el sizer y la ventana
    content_->Show(bpm_row_, !simplified);
    content_->Show(eq_row_, !simplified);
    content_->Show(cues_section_, !simplified);
    content_->Layout();
}

char DeckPanel::Letter() const noexcept
{
    return deck_index_ == 1 ? 'B' : 'A';
}

} // namespace ohs::ui
