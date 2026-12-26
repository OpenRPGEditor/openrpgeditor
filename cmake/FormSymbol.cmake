# Keep the filename and the identifier used by the live editor stable.
function(ore_form_symbol output name)
  string(REGEX REPLACE "([A-Z]+)([A-Z][a-z])" "\\1_\\2" symbol "${name}")
  string(REGEX REPLACE "([a-z0-9])([A-Z])" "\\1_\\2" symbol "${symbol}")
  string(TOUPPER "${symbol}" symbol)
  set("${output}" "${symbol}" PARENT_SCOPE)
endfunction()
