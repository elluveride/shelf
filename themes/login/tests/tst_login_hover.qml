import QtQuick
import QtTest
import "../" as LoginTheme

TestCase {
    name: "LoginScreenHoverGeometry"
    when: windowShown

    Component {
        id: screenComponent
        LoginTheme.LoginScreen {
            revealed: true
        }
    }

    function rectIsInside(item, container) {
        const topLeft = item.mapToItem(container, 0, 0)
        return topLeft.x >= 0 && topLeft.y >= 0
            && topLeft.x + item.width <= container.width
            && topLeft.y + item.height <= container.height
    }

    function verifyScreenGeometry(screenWidth, screenHeight) {
        const screen = createTemporaryObject(screenComponent, this, { width: screenWidth, height: screenHeight })
        verify(screen !== null)

        const target = findChild(screen, "unlockHoverTarget")
        const avatar = findChild(screen, "whoFace")
        const pill = findChild(screen, "pill")
        verify(target !== null, "hover target must be addressable for geometry QA")
        verify(avatar !== null, "account avatar must be addressable for geometry QA")
        verify(pill !== null, "password pill must be addressable for geometry QA")

        verify(rectIsInside(avatar, target), "idle avatar must remain inside the hover target")
        screen.fieldWanted = true
        wait(260)
        verify(rectIsInside(avatar, target), "revealed avatar must remain inside the hover target")
        verify(rectIsInside(pill, target), "revealed password field must remain inside the hover target")
        screen.destroy()
    }

    function test_hoverTargetCoversIdleAndRevealedAccountAndFieldAtCommonSizes() {
        const sizes = [[800, 480], [1408, 881], [1920, 1080], [280, 320]]
        for (const size of sizes)
            verifyScreenGeometry(size[0], size[1])
    }
}
