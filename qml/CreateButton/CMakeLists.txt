qt_add_library(create_button STATIC)
qt_add_qml_module(create_button
    URI CreateButton
    VERSION 1.0
    QML_FILES
        CreateButton.qml
    RESOURCES
      square-plus.svg
)

target_link_libraries(create_button
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
)
