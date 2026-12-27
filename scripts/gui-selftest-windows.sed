# scripts/gui-selftest.txt on Windows: what depends on the fonts there. test-windows-vm.sh fails if a rule finds nothing.
# Consolas 15: 8.247 wide, 17.56 high; the fonts under Wine: 7.5 wide, 21.72 high.
s/DejaVu Sans Mono/Consolas/g
s/dejavu sans mono/consolas/g
s/DejaVu Sans/Segoe UI/g
# The limit is for Wine, which draws nothing for wider runs. Windows wraps, and shows the first 32 KiB of a longer line.
s/^expect-max-layout-width 16000$/expect-max-layout-width 300000/
# 24 characters and two margins
s/^client-width 191$/client-width 209/
s/^client-width 192$/client-width 210/
# 16 rows high; 60 characters wide
s/^expect-figure-box 695 347$/expect-figure-box 562 281/
s/^expect-figure-box 450 225$/expect-figure-box 495 247/
# The text starts at (975 - 60 * 8.247) / 2 = 240, and "a" after three characters of 15 and a space of 4 later
s/^click-at 317 11$/click-at 291 11/
# Wine 9 widens only the first of two such characters, and draws a heart in one column
s/| カナ文字 | 333 |/| English, カナ and 한글 ❤️⚠️ x | 333 |/
# Steps for the hit test of DirectWrite, a stub in Wine 9
s/^# on Windows: //
