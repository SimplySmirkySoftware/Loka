# Keep the field builder's first, successful append. Send the linked append
# to a consumed builder so ignoring false would publish a valid prefix.
file(READ "${INPUT}" source)
string(REPLACE "field1(2);" "field1(2);\n      loka::app::AttributedString::Builder spent(1);\n      spent.build();"
  injected "${source}")
string(REPLACE "field1.appendLink(" "spent.appendLink(" injected "${injected}")
file(WRITE "${OUTPUT}" "${injected}")
