"""A full-screen "game" that locks the pointer through SDL's relative mouse mode, for fullscreen-bar.py:
FSBAR_LOCK_CMD='uv run --with pygame-ce python tools/dev/pointer-lock-game.py'. It locks on the first pointer motion
(the nested KWin has a pointer only while fakeinput runs)."""
import os
import sys

os.environ["SDL_VIDEODRIVER"] = "wayland"
import pygame  # noqa: E402

pygame.init()
screen = pygame.display.set_mode((0, 0), pygame.FULLSCREEN)
pygame.display.set_caption("Pointer Lock Test")
font, clock, locked = pygame.font.Font(None, 60), pygame.time.Clock(), False
while True:
    for e in pygame.event.get():
        if e.type == pygame.QUIT:
            sys.exit()
        if e.type == pygame.MOUSEMOTION and not locked:
            pygame.mouse.set_relative_mode(False)
            pygame.mouse.set_relative_mode(True)
            locked = True
    screen.fill((20, 60, 20))
    screen.blit(font.render("Game (pointer locked)", 1, (255, 255, 255)), (100, 300))
    pygame.display.flip()
    clock.tick(30)
