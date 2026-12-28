pragma Singleton
import QtQml

// Every display has its own LockScreen.qml and UnlockFlow, but there is one PAM conversation. PAM asks all of them; this
// tells the others that one has answered. No passwords in here.
QtObject {
    signal given(var flow)
}
