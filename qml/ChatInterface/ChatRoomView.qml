import QtQuick
import QtQuick.Controls

Item {
    id: chatRoom

    required property Theme theme
    property var appBackend: null

    property bool selectedIsGroup: false
    property string selectedChatId: ""
    
    property string selectedChatName: ""
    property bool selectedPeerOnline: false

    signal openSyncFolderRequested(bool isGroup, string chatId, string chatName)

    readonly property string localDeviceName: {

        if (!appBackend)
            return ""
    
            if (appBackend.deviceName !== undefined)
            return String(appBackend.deviceName)
    
            if (appBackend.localName !== undefined)
            return String(appBackend.localName)
        return ""
    }

    readonly property string localUserId: {
        if (!appBackend)
            return ""

            if (appBackend.userId !== undefined)
            return String(appBackend.userId)

            if (appBackend.localUid !== undefined)

            return String(appBackend.localUid)
        return ""
    }

    ChatSidebar {
        id: sidebar
        anchors.top: parent.top


        anchors.bottom: parent.bottom
        anchors.left: parent.left
        theme: chatRoom.theme

        usersModel: chatRoom.appBackend ? chatRoom.appBackend.users : null
        groupsModel: chatRoom.appBackend ? chatRoom.appBackend.groups : null

        selectedIsGroup: chatRoom.selectedIsGroup
        selectedChatId: chatRoom.selectedChatId



        deviceName: chatRoom.localDeviceName
        userId: chatRoom.localUserId



        onPeerSelected: function(uid, name, online) {
            chatRoom.selectedIsGroup = false
        
            chatRoom.selectedChatId = uid
            chatRoom.selectedChatName = name
        
            chatRoom.selectedPeerOnline = online
        }




        onGroupSelected: function(groupId, name) {
        
        
            chatRoom.selectedIsGroup = true
        
            chatRoom.selectedChatId = groupId
        
            chatRoom.selectedChatName = name
            chatRoom.selectedPeerOnline = false
        }

        onAddPeerClicked: addPeerDialog.open()


        onCreateGroupClicked: createGroupDialog.open()
        onToggleThemeClicked: chatRoom.theme.dark = !chatRoom.theme.dark
    }

    ChatView {
        id: chatView
        anchors.top: parent.top



        anchors.bottom: parent.bottom
        anchors.left: sidebar.right
        anchors.right: parent.right

        theme: chatRoom.theme
        isGroup: chatRoom.selectedIsGroup
        chatId: chatRoom.selectedChatId


        chatName: chatRoom.selectedChatName
        peerOnline: chatRoom.selectedPeerOnline



        messagesModel: (chatRoom.appBackend && chatRoom.selectedChatId.length > 0) ? chatRoom.appBackend.messagesFor(chatRoom.selectedIsGroup, chatRoom.selectedChatId): null



                       onSendRequested: function(text) {
        
                           if (chatRoom.appBackend && chatRoom.selectedChatId.length > 0) {
        
                       
                               chatRoom.appBackend.sendMessage(chatRoom.selectedIsGroup, chatRoom.selectedChatId, text)
            }
        }

        onFileSelected: function(fileUrl) {



            if (chatRoom.appBackend && typeof chatRoom.appBackend.sendFile === "function") {
                chatRoom.appBackend.sendFile(chatRoom.selectedIsGroup, chatRoom.selectedChatId, fileUrl)
            }
        }

        onOpenSyncFolderRequested: function() {
            chatRoom.openSyncFolderRequested(chatRoom.selectedIsGroup, chatRoom.selectedChatId, chatRoom.selectedChatName)
        }
    }

    AddPeerDialog {
        id: addPeerDialog
        
        theme: chatRoom.theme

        onPeerAdded: function(name) {


            
            if (chatRoom.appBackend && typeof chatRoom.appBackend.addUser === "function") {
                chatRoom.appBackend.addUser(name)
            }
        }
    }

    CreateGroupDialog {
        id: createGroupDialog
        theme: chatRoom.theme


        
        usersModel: chatRoom.appBackend ? chatRoom.appBackend.users : null

        onGroupCreated: function(name, memberUids) {

            
            if (chatRoom.appBackend) {


                
                chatRoom.appBackend.createGroup(name, memberUids)
            }
        }
    }
}
