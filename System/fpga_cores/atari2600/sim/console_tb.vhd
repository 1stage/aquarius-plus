-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use ieee.std_logic_textio.all;
use std.textio.all;

entity console_tb is
    generic (external_cart : boolean := false;
             cart_file : string := "";
             mapper : natural := 0;
             last_bank : natural := 3;
             test_title : boolean := false;
             test_ports : boolean := false;
             right_difficulty_a : boolean := false;
             title_wait_ms : positive := 340);
end entity;

architecture sim of console_tb is
    signal clk : std_logic := '0';
    signal reset : std_logic := '1';
    signal joystick : std_logic_vector(4 downto 0) := "11111";
    signal joystick_two : std_logic_vector(4 downto 0) := "11111";
    signal switches : std_logic_vector(7 downto 0);
    signal color_index : std_logic_vector(6 downto 0);
    signal hblank, vblank, vsync : std_logic;
    signal use_sram : std_logic;
    signal sram_address : std_logic_vector(14 downto 0);
    signal sram_data : std_logic_vector(7 downto 0);
    signal sram_read_ram, write_request : std_logic;
    signal write_address : std_logic_vector(10 downto 0);
    signal write_data : std_logic_vector(7 downto 0);
    type scratch_t is array (0 to 2047) of std_logic_vector(7 downto 0);
    signal scratch : scratch_t := (others => x"00");
    signal complete : boolean := false;
    signal title_frames, title_transitions : natural := 0;
    type sram_t is array (0 to 32767) of std_logic_vector(7 downto 0);

    impure function load_sram return sram_t is
        file image : text;
        variable row : line;
        variable data : sram_t := (others => x"00");
        variable addr : natural := 0;
    begin
        if external_cart then
            if cart_file = "" then
                file_open(image, "joystick-green.hex", read_mode);
            else
                file_open(image, cart_file, read_mode);
            end if;
            while not endfile(image) loop
                readline(image, row);
                hread(row, data(addr));
                addr := addr + 1;
            end loop;
            file_close(image);
        end if;
        return data;
    end function;
    constant sram : sram_t := load_sram;
begin
    clk <= not clk after 140 ns when not complete else '0';
    use_sram <= '1' when external_cart else '0';
    switches <= x"BF" when right_difficulty_a else x"3F";
    sram_data <= scratch(to_integer(unsigned(sram_address(10 downto 0)))) after 25 ns when sram_read_ram = '1'
                 else sram(to_integer(unsigned(sram_address))) after 25 ns;
    process (clk)
        variable previous_request : std_logic := '0';
    begin
        if falling_edge(clk) and write_request /= previous_request then
            scratch(to_integer(unsigned(write_address))) <= write_data;
            previous_request := write_request;
        end if;
    end process;

    unit : entity work.atari_console
        port map (
            clk => clk, reset => reset, pause => '0', joystick => joystick,
            joystick_two => joystick_two, console_switches => switches, sram_active => use_sram,
            cart_mode => std_logic_vector(to_unsigned(mapper, 4)), cart_slot => '0',
            cart_last_bank => std_logic_vector(to_unsigned(last_bank, 4)),
            sram_address => sram_address, sram_data => sram_data, sram_read_ram => sram_read_ram,
            ram_write => write_request, ram_write_slot => open,
            ram_write_address => write_address, ram_write_data => write_data,
            color_index => color_index, hblank => hblank, vblank => vblank, vsync => vsync, audio_sample => open
        );
    reset <= '0' after 20 us;

    process is
        variable last_vsync, last_hblank : std_logic := '0';
        variable frame, pixel, lines, marker_pixels, fire_pixels : natural := 0;
        variable first_marker, resting_marker : natural := 160;
        variable green_background : boolean := false;
        variable previous_color : std_logic_vector(6 downto 0) := (others => '0');
        variable color_changes : natural := 0;
        variable left_red, right_red, idle_left, idle_right : natural := 0;
    begin
        wait until falling_edge(clk);
        if hblank = '0' and vblank = '0' then
            if mapper >= 5 and not test_title then
                assert color_index /= "0100011"
                    report "The cartridge reported a mapper error (red background)" severity failure;
            end if;
            if last_hblank = '1' then
                pixel := 0;
                lines := lines + 1;
            end if;
            -- The original artwork cartridge uses $44 for a lit arrow or
            -- fire button. Ignore the labels and switches above the sticks.
            if test_ports and lines > 32 and color_index = "0100010" then
                if pixel < 80 then left_red := left_red + 1;
                else right_red := right_red + 1;
                end if;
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
            if color_index /= previous_color then
                color_changes := color_changes + 1;
            end if;
            previous_color := color_index;
            pixel := pixel + 1;
        end if;
        if not test_title and last_hblank = '0' and hblank = '1' and vblank = '0' and frame > 1 then
            assert pixel = 160 report "TIA active line was" & integer'image(pixel) & " clocks" severity failure;
        end if;
        if last_vsync = '0' and vsync = '1' then
            frame := frame + 1;
            if test_ports then
                case frame is
                    when 3 =>
                        assert lines = 192 report "Incorrect Joystick Ports Check height" severity failure;
                        idle_left := left_red;
                        idle_right := right_red;
                        joystick <= "01010"; -- Right, down, fire.
                    when 6 =>
                        assert left_red > idle_left + 10 and right_red = idle_right
                            report "Player 1 did not light only its own direction and fire indicators" severity failure;
                        joystick <= "11111";
                        joystick_two <= "10100"; -- Left, up, fire.
                    when 9 =>
                        assert right_red > idle_right + 10 and left_red = idle_left
                            report "Player 2 did not light only its own direction and fire indicators" severity failure;
                        joystick <= "01010";
                    when 12 =>
                        assert left_red > idle_left + 10 and right_red > idle_right + 10
                            report "The diagnostic did not show both controllers simultaneously" severity failure;
                        joystick <= "11111";
                        joystick_two <= "11111";
                    when 15 =>
                        assert left_red = idle_left and right_red = idle_right
                            report "A joystick indicator stayed lit after release" severity failure;
                        report "PASS: the original artwork cartridge shows independent diagonals and fire on both ports";
                        complete <= true;
                    when others => null;
                end case;
            elsif test_title then
                title_frames <= frame;
                title_transitions <= color_changes;
                if frame >= 9 and lines > 0 and color_changes > 100 then
                    report "PASS: title produced " & natural'image(frame) & " sync pulses and " & natural'image(color_changes) &
                           " active-picture color changes";
                    complete <= true;
                end if;
            else
                case frame is
                    when 3 =>
                        assert lines = 192 report "Unexpected active raster height" severity failure;
                        assert marker_pixels = 64 report "Expected two 4 by 8 resting markers" severity failure;
                        assert green_background = (external_cart and cart_file = "")
                            report "Incorrect cartridge selected" severity failure;
                        resting_marker := first_marker;
                        joystick(4) <= '0'; -- Right on SWCHA bit 7.
                    when 6 =>
                        assert first_marker > resting_marker and first_marker < 80
                            report "Right did not move the markers" severity failure;
                        joystick <= "11110";
                    when 9 =>
                        assert marker_pixels = 0 and fire_pixels = 64
                            report "Fire did not change both markers" severity failure;
                        report "PASS: cartridge boots, draws 160x192, moves right and responds to fire. " &
                               "External SRAM: " & boolean'image(external_cart) & ", mapper: " & natural'image(mapper);
                        complete <= true;
                    when others => null;
                end case;
            end if;
            lines := 0;
            marker_pixels := 0;
            fire_pixels := 0;
            first_marker := 160;
            green_background := false;
            left_red := 0;
            right_red := 0;
        end if;
        last_vsync := vsync;
        last_hblank := hblank;
    end process;

    process is
    begin
        if test_ports then
            wait for 340 ms;
            assert complete report "Timed out waiting for Joystick Ports Check" severity failure;
        elsif test_title then
            wait for title_wait_ms * 1 ms;
            assert complete report "Startup timed out after " & natural'image(title_frames) &
                " sync pulses and " & natural'image(title_transitions) & " active-picture color changes" severity failure;
        else
            wait for 170 ms;
            assert complete report "Timed out waiting for the cartridge" severity failure;
        end if;
        wait;
    end process;
end architecture;
