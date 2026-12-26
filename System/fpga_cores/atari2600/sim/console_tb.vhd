-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.joystick_rom.all;

entity console_tb is
    generic (external_cart : boolean := false);
end entity;

architecture sim of console_tb is
    signal clk : std_logic := '0';
    signal reset : std_logic := '1';
    signal joystick : std_logic_vector(4 downto 0) := "11111";
    signal color_index : std_logic_vector(6 downto 0);
    signal hblank, vblank, vsync : std_logic;
    signal use_sram : std_logic;
    signal sram_address : std_logic_vector(11 downto 0);
    signal sram_data : std_logic_vector(7 downto 0);
    signal complete : boolean := false;
begin
    clk <= not clk after 140 ns when not complete else '0';
    use_sram <= '1' when external_cart else '0';
    assert cartridge(17) = x"A9" and cartridge(18) = x"82" and cartridge(19) = x"85" and cartridge(20) = x"09"
        report "The diagnostic's background initialization moved" severity failure;
    sram_data <= x"C8" after 25 ns when unsigned(sram_address) = 18 else
                 cartridge(to_integer(unsigned(sram_address))) after 25 ns;
    unit : entity work.atari_console
        port map (clk, reset, joystick, use_sram, '0', sram_address, sram_data, color_index, hblank, vblank, vsync);
    reset <= '0' after 20 us;

    process is
        variable last_vsync, last_hblank : std_logic := '0';
        variable frame, pixel, lines, marker_pixels, fire_pixels : natural := 0;
        variable first_marker, resting_marker : natural := 160;
        variable green_background : boolean := false;
    begin
        wait until falling_edge(clk);
        if hblank = '0' and vblank = '0' then
            if last_hblank = '1' then
                pixel := 0;
                lines := lines + 1;
            end if;
            if color_index = "0011111" then   -- $3E >> 1
                marker_pixels := marker_pixels + 1;
                if pixel < first_marker then
                    first_marker := pixel;
                end if;
            elsif color_index = "1010111" then -- $AE >> 1
                fire_pixels := fire_pixels + 1;
            elsif color_index = "1100100" then -- $C8 >> 1, from external SRAM
                green_background := true;
            end if;
            pixel := pixel + 1;
        end if;
        if last_hblank = '0' and hblank = '1' and vblank = '0' and frame > 1 then
            assert pixel = 160 report "TIA active line was" & integer'image(pixel) & " clocks" severity failure;
        end if;
        if last_vsync = '0' and vsync = '1' then
            frame := frame + 1;
            case frame is
                when 3 =>
                    assert lines = 192 report "Unexpected active raster height" severity failure;
                    assert marker_pixels = 64 report "Expected two 4 by 8 resting markers" severity failure;
                    assert green_background = external_cart report "Incorrect cartridge selected" severity failure;
                    resting_marker := first_marker;
                    joystick(4) <= '0'; -- Right on SWCHA bit 7.
                when 6 =>
                    assert first_marker > resting_marker and first_marker < 80
                        report "Right did not move the markers" severity failure;
                    joystick <= "11110";
                when 9 =>
                    assert marker_pixels = 0 and fire_pixels = 64
                        report "Fire did not change both markers" severity failure;
                    report "PASS: cartridge boots, draws 160x192, moves right and responds to fire. External SRAM: " & boolean'image(external_cart);
                    complete <= true;
                when others => null;
            end case;
            lines := 0;
            marker_pixels := 0;
            fire_pixels := 0;
            first_marker := 160;
            green_background := false;
        end if;
        last_vsync := vsync;
        last_hblank := hblank;
    end process;

    process is
    begin
        wait for 170 ms;
        assert complete report "Timed out waiting for the cartridge" severity failure;
        wait;
    end process;
end architecture;
