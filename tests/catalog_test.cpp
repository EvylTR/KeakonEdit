// Test del catálogo: verifica que el port de catalogs.py quedó completo.
// Compilar:  g++ -std=c++17 -I src src/Catalog.cpp tests/catalog_test.cpp -o catalog_test
// Ejecutar:  ./catalog_test
#include <cassert>
#include <cstdio>
#include <set>

#include "Catalog.h"

int main() {
    const auto& f = keakon::filters();
    const auto& e = keakon::effects();
    const auto& t = keakon::transitions();
    const auto& s = keakon::textStyles();

    assert(f.size() == 20);
    assert(e.size() == 18);
    assert(t.size() == 15);
    assert(s.size() == 10);

    // Ids únicos en cada lista.
    auto checkUnique = [](auto ids) {
        std::set<std::string> seen;
        for (const auto& id : ids) assert(seen.insert(id).second);
    };
    std::vector<std::string> fIds, eIds, tIds, sIds;
    for (const auto& x : f) fIds.push_back(x.id);
    for (const auto& x : e) eIds.push_back(x.id);
    for (const auto& x : t) tIds.push_back(x.id);
    for (const auto& x : s) sIds.push_back(x.id);
    checkUnique(fIds);
    checkUnique(eIds);
    checkUnique(tIds);
    checkUnique(sIds);

    // Muestras: el filtro Cine y el efecto Glitch deben existir con sus datos.
    assert(f[1].id == "cine");
    assert(f[1].ffmpeg == "eq=brightness=0:contrast=1.15:saturation=1.1");
    assert(e[1].id == "glitch" && e[1].kind == "shader");
    assert(t[1].id == "fade" && t[1].name == "Fundido");
    assert(s[1].id == "neon" && s[1].color == "#14e5c5");

    // Registro de efectos propios (sin tocar el motor): un efecto nuevo se
    // añade al catálogo, se encuentra por id y no se puede duplicar.
    assert(keakon::registerEffect(
        {"mi-efecto", "Mi efecto", "Efecto de prueba", "shader",
         "gblur=sigma=4", "mi-efecto.frag"}));
    assert(keakon::effects().size() == 19);
    const keakon::Effect* custom = keakon::findEffect("mi-efecto");
    assert(custom != nullptr && custom->ffmpeg == "gblur=sigma=4");
    assert(custom->shader == "mi-efecto.frag");
    assert(!keakon::registerEffect(
        {"mi-efecto", "Duplicado", "No debe entrar", "shader", "", ""}));
    assert(keakon::effects().size() == 19);
    assert(keakon::registerFilter(
        {"mi-filtro", "Mi filtro", "eq=brightness=0.1", 0.1, 1.0, 1.0}));
    assert(keakon::findFilter("mi-filtro") != nullptr);
    assert(!keakon::registerFilter(
        {"cine", "Duplicado", "", 0.0, 1.0, 1.0}));  // id base: no duplicar
    // find* por id inexistente devuelve nullptr.
    assert(keakon::findFilter("no-existe") == nullptr);
    assert(keakon::findTransition("no-existe") == nullptr);
    assert(keakon::findTextStyle("no-existe") == nullptr);
    // Filtros solo para video/imagen/overlay, no para texto/audio.
    assert(keakon::isFilterApplicableTo("video"));
    assert(keakon::isFilterApplicableTo("image"));
    assert(!keakon::isFilterApplicableTo("text"));
    assert(!keakon::isFilterApplicableTo("audio"));

    std::printf("KeakonEdit catalogo OK: %zu filtros, %zu efectos, "
                "%zu transiciones, %zu estilos de texto\n",
                f.size(), e.size(), t.size(), s.size());
    return 0;
}
