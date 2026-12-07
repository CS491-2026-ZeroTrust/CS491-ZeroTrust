qt_add_library(join_button STATIC)
qt_add_qml_module(join_button
    URI JoinButton
    VERSION 1.0
    QML_FILES
        JoinButton.qml
    RESOURCES 
      door-enter.svg
)

target_link_libraries(join_button
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
)
