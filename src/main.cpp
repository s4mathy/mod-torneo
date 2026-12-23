#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <chrono>
#include <map>
using namespace geode::prelude;

static long long ahora() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
static std::string ruta(std::string const& rama) {
    auto m = Mod::get();
    return m->getSettingValue<std::string>("url") + "/salas/" + m->getSettingValue<std::string>("sala")
        + "/" + rama + "/" + m->getSettingValue<std::string>("jugador") + ".json";
}
static std::map<long long, int> mejores; // mejor % por ronda

class $modify(Torneo, PlayLayer) {
    struct Fields {
        async::TaskHolder<web::WebResponse> consulta;
        CCLabelBMFont* texto = nullptr;
        long long inicio = 0, fin = 0, intento = 0;
        int nivel = 0, enviado = -1;
        float espera = 0;
    };

#if GEODE_COMP_GD_VERSION >= 22090
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
#else
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
#endif
        auto size = CCDirector::get()->getWinSize();
        auto texto = CCLabelBMFont::create("", "bigFont.fnt");
        texto->setScale(.45f);
        texto->setPosition({size.width / 2, size.height - 30});
        this->addChild(texto, 1000);
        m_fields->texto = texto;
        m_fields->intento = ahora();
        this->schedule(schedule_selector(Torneo::consultar), 3.f);
        this->consultar(0);
        return true;
    }

    void consultar(float) {
        m_fields->consulta.spawn(web::WebRequest().get(ruta("jugadores")), [this](web::WebResponse res) {
            if (!res.ok()) return;
            auto json = res.json();
            if (!json) return;
            auto v = json.unwrap();
            auto f = m_fields.self();
            f->nivel = v["nivel"].asInt().unwrapOr(0);
            f->inicio = v["inicio"].asInt().unwrapOr(0);
            f->fin = v["fin"].asInt().unwrapOr(0);
        });
    }

    bool esNivel() {
        return m_fields->nivel == m_level->m_levelID.value() && !m_isPracticeMode && !m_isTestMode;
    }
    // Cuenta si el intento EMPEZÓ dentro del tiempo, aunque termine después
    bool cuenta() {
        auto f = m_fields.self();
        return esNivel() && f->intento >= f->inicio && f->intento < f->fin;
    }

    void enviar(int pct) {
        auto f = m_fields.self();
        auto& mejor = mejores[f->inicio];
        mejor = std::max(mejor, pct);
        if (mejor == f->enviado) return;
        f->enviado = mejor;
        web::WebRequest req;
        req.bodyJSON(matjson::makeObject({{"inicio", f->inicio}, {"mejor", mejor}}));
        async::spawn(req.put(ruta("res")), [](web::WebResponse r) {
            if (!r.ok()) log::warn("No se pudo enviar: {}", r.code());
        });
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto f = m_fields.self();
        if (!f->texto) return;
        if (!esNivel()) { f->texto->setString(""); return; }
        long long seg = std::max(0LL, (f->fin - ahora() + 999) / 1000);
        std::string t = seg > 0 ? fmt::format("{}:{:02}", seg / 60, seg % 60)
            : cuenta() ? "ULTIMO INTENTO" : "TIEMPO TERMINADO";
        f->texto->setString(t.c_str());
        f->espera += dt;
        if (f->espera >= 1.f && cuenta()) { f->espera = 0; enviar(this->getCurrentPercentInt()); }
    }

    void resetLevel() {
        if (m_fields->texto && cuenta()) enviar(this->getCurrentPercentInt());
        PlayLayer::resetLevel();
        m_fields->intento = ahora();
    }
    void levelComplete() {
        if (cuenta()) enviar(100);
        PlayLayer::levelComplete();
    }
    void onQuit() {
        if (cuenta()) enviar(this->getCurrentPercentInt());
        PlayLayer::onQuit();
    }
};
