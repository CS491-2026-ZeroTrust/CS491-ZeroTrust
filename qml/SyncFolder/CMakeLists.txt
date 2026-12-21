qt_add_library(sync_folder STATIC)
qt_add_qml_module(sync_folder
    URI SyncFolder
    VERSION 1.0
    QML_FILES
        SyncFolderView.qml
    RESOURCES
        icons/folder.svg
        icons/file.svg
        icons/chevron.svg
        icons/synced.svg
        icons/syncing.svg
        icons/conflict.svg
)

target_link_libraries(sync_folder
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
)
