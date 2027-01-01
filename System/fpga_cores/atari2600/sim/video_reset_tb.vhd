-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use ieee.std_logic_textio.all;
use std.textio.all;

entity video_reset_tb is
end entity;

architecture sim of video_reset_tb is
    type rom_t is array (0 to 4095) of std_logic_vector(7 downto 0);

    impure function load_rom(filename : string) return rom_t is
        file image : text open read_mode is filename;
        variable row : line;
        variable data : rom_t;
    begin
        for address in data'range loop
            readline(image, row);
            hread(row, data(address));
        end loop;
        return data;
    end function;

    constant playfield_rom : rom_t := load_rom("playfield-timing-check.hex");
    constant idle_watch_rom : rom_t := load_rom("tia-idle-watch.hex");
    constant black : std_logic_vector(6 downto 0) := "0000000";
    constant right_green : std_logic_vector(6 downto 0) := "1100100";
    signal clk : std_logic := '0';
    signal reset : std_logic := '1';
    signal idle_watch, complete : boolean := false;
    signal address : std_logic_vector(14 downto 0);
    signal data : std_logic_vector(7 downto 0);
    signal joystick : std_logic_vector(4 downto 0) := "11111";
    signal color : std_logic_vector(6 downto 0);
    signal audio : std_logic_vector(4 downto 0);
    signal hblank, vblank, vsync : std_logic;
begin
    clk <= not clk after 140 ns when not complete else '0';
    data <= x"00" after 25 ns when is_x(address) else
            idle_watch_rom(to_integer(unsigned(address(11 downto 0)))) after 25 ns when idle_watch else
            playfield_rom(to_integer(unsigned(address(11 downto 0)))) after 25 ns;

    console : entity work.atari_console
        port map (
            clk => clk, reset => reset, pause => '0', joystick => joystick,
            console_switches => x"3F", sram_active => '1', cart_mode => x"0",
            cart_last_bank => x"0", cart_slot => '0',
            sram_address => address, sram_data => data, sram_read_ram => open,
            ram_write => open, ram_write_slot => open, ram_write_address => open,
            ram_write_data => open, color_index => color, hblank => hblank,
            vblank => vblank, vsync => vsync, audio_sample => audio
        );

    process is
        procedure expect_picture(
            constant background : in std_logic_vector(6 downto 0);
            constant has_playfield : in boolean;
            constant has_sound : in boolean
        ) is
            variable pixel_count, foreground_count : natural := 0;
            variable heard : boolean := false;
        begin
            -- Allow a complete frame for the cartridge to react to input or reset.
            wait until rising_edge(vsync);
            wait until rising_edge(vsync);
            wait until falling_edge(vsync);
            loop
                wait until falling_edge(clk);
                exit when vsync = '1';
                if vblank = '0' and hblank = '0' then
                    pixel_count := pixel_count + 1;
                    -- TIA blanks the last sample at the right edge.
                    if color /= background and not (pixel_count mod 160 = 0 and color = black) then
                        foreground_count := foreground_count + 1;
                    end if;
                    if audio /= "00000" then
                        heard := true;
                    end if;
                end if;
            end loop;
            assert pixel_count = 160 * 192 report "The diagnostic did not render a complete NTSC frame" severity failure;
            assert (foreground_count /= 0) = has_playfield
                report "Unexpected foreground pixel count " & natural'image(foreground_count) severity failure;
            assert heard = has_sound report "Unexpected audio from the selected diagnostic" severity failure;
        end procedure;
    begin
        wait for 20 us;
        reset <= '0';
        expect_picture(black, true, false);

        -- A successful selector load swaps ROMs and restarts the same console.
        reset <= '1';
        idle_watch <= true;
        wait for 20 us;
        reset <= '0';
        expect_picture(black, false, false);

        joystick <= "01111";
        expect_picture(right_green, false, true);
        joystick <= "11111";
        expect_picture(right_green, false, false);

        -- Ctrl+Esc clears the trace and restarts the active cartridge.
        reset <= '1';
        wait for 20 us;
        reset <= '0';
        expect_picture(black, false, false);
        report "PASS: TIA playfield clears on cartridge replacement; Idle Watch latches Right and clears on warm reset";
        complete <= true;
        wait;
    end process;

    process is
    begin
        wait for 400 ms;
        assert complete report "Video reset regression timed out" severity failure;
        wait;
    end process;
end architecture;
