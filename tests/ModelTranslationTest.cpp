#include "glacier/core/Translation.hpp"
#include "Utils/Translation.hpp"

#include <cstdlib>
#include <string>

int main(int argc, char** argv) {
  if (argc != 4) {
    return EXIT_FAILURE;
  }

  auto& catalogs = glacier::translations();
  if (!catalogs.load({argv[1], argv[2]})) {
    return EXIT_FAILURE;
  }

  rpgm::i18n::setTranslator(&glacier::tr);
  catalogs.setPseudoTranslationEnabled(true);
  if (trNOOP("Wait") != "Wait" || trNOOP("Show Text") != "Show Text") {
    return EXIT_FAILURE;
  }

  if (!catalogs.merge(argv[3]) || trNOOP("Wait") != "Warten" || trNOOP("Show Text") != "Show Text") {
    return EXIT_FAILURE;
  }

  if (!catalogs.reload() || rpgm::i18n::trFormat("{0} of {1}", 2, 5) != "5 enthält 2") {
    return EXIT_FAILURE;
  }

  rpgm::i18n::setTranslator(nullptr);
  return trNOOP("Wait") == "Wait" ? EXIT_SUCCESS : EXIT_FAILURE;
}
