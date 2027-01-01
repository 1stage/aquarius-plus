-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use std.textio.all;

entity audio_tb is
    generic (cart_file : string := "tia-audio-check.hex");
end entity;

architecture sim of audio_tb is
    signal clk : std_logic := '0';
    signal reset : std_logic := '1';
    signal joystick : std_logic_vector(4 downto 0) := "11111";
    signal vsync : std_logic;
    signal sram_address : std_logic_vector(14 downto 0);
    signal sram_data : std_logic_vector(7 downto 0);
    signal audio_sample : std_logic_vector(4 downto 0);
    signal complete : boolean := false;
    type rom_t is array (0 to 4095) of std_logic_vector(7 downto 0);

    function hex_digit(digit : character) return natural is
    begin
        case digit is
            when '0' to '9' => return character'pos(digit) - character'pos('0');
            when 'A' to 'F' => return character'pos(digit) - character'pos('A') + 10;
            when others =>
                assert false report "Invalid hex digit in the audio diagnostic cartridge" severity failure;
                return 0;
        end case;
    end function;

    impure function load_rom return rom_t is
        file image : text open read_mode is cart_file;
        variable row : line;
        variable data : rom_t;
    begin
        for address in data'range loop
            assert not endfile(image) report "Expected a 4 KiB audio diagnostic cartridge" severity failure;
            readline(image, row);
            assert row'length >= 2 report "Expected a hex byte in the audio diagnostic cartridge" severity failure;
            data(address) := std_logic_vector(to_unsigned(16 * hex_digit(row(1)) + hex_digit(row(2)), 8));
        end loop;
        assert data(0) = x"78" and data(1) = x"D8"
            report "Unexpected TIA Audio Check cartridge data" severity failure;
        return data;
    end function;

    constant rom : rom_t := load_rom;
    constant scanline_clocks : positive := 228;
    constant sample_clocks : positive := 28572; -- About 8 ms at the TIA color clock.

begin
    clk <= not clk after 140 ns when not complete else '0';
    sram_data <= rom(to_integer(unsigned(sram_address(11 downto 0)))) after 25 ns
        when not is_x(sram_address) else x"00";

    console : entity work.atari_console
        port map (
            clk => clk, reset => reset, pause => '0', joystick => joystick,
            console_switches => x"3F", sram_active => '1', cart_mode => x"0", cart_slot => '0',
            cart_last_bank => x"1",
            sram_address => sram_address, sram_data => sram_data, color_index => open,
            sram_read_ram => open, ram_write => open, ram_write_slot => open,
            ram_write_address => open, ram_write_data => open,
            hblank => open, vblank => open, vsync => vsync, audio_sample => audio_sample
        );

    process is
        procedure select_input(buttons : std_logic_vector(4 downto 0)) is
        begin
            joystick <= buttons;
            wait until rising_edge(vsync);
            wait for 1 ms; -- The ROM updates AUDC, AUDF, and AUDV just after VSYNC.
        end procedure;

        procedure check_silence(label_text : string; clocks : positive := sample_clocks) is
        begin
            for tick in 1 to clocks loop
                wait until falling_edge(clk);
                assert audio_sample = "00000" report label_text & " was not silent" severity failure;
            end loop;
        end procedure;

        procedure check_tone(label_text : string; volume, divisor : positive) is
            variable sample_value, previous_value : natural := 0;
            variable previous_edge, penultimate_edge, transitions : natural := 0;
            variable period_clocks : integer;
        begin
            for tick in 1 to sample_clocks loop
                wait until falling_edge(clk);
                assert not is_x(audio_sample) report label_text & " was undefined" severity failure;
                sample_value := to_integer(unsigned(audio_sample));
                assert sample_value = 0 or sample_value = volume
                    report label_text & " had an unexpected volume" severity failure;
                if tick > 1 and sample_value /= previous_value then
                    if transitions >= 2 then
                        period_clocks := tick - penultimate_edge;
                        assert abs(period_clocks - divisor * scanline_clocks) <= scanline_clocks
                            report label_text & " had an unexpected period of " & integer'image(period_clocks) &
                                   " TIA clocks" severity failure;
                    end if;
                    penultimate_edge := previous_edge;
                    previous_edge := tick;
                    transitions := transitions + 1;
                end if;
                previous_value := sample_value;
            end loop;
            assert transitions >= 5 report label_text & " had too few transitions" severity failure;
        end procedure;

        procedure check_mix is
            variable sample_value : natural;
            variable saw_low, saw_one, saw_both : boolean := false;
        begin
            for tick in 1 to sample_clocks loop
                wait until falling_edge(clk);
                assert not is_x(audio_sample) report "The two-channel mix was undefined" severity failure;
                sample_value := to_integer(unsigned(audio_sample));
                case sample_value is
                    when 0 => saw_low := true;
                    when 12 => saw_one := true;
                    when 24 => saw_both := true;
                    when others => assert false report "Unexpected two-channel mix volume" severity failure;
                end case;
            end loop;
            assert saw_low and saw_one and saw_both
                report "Expected neither, one, and both channels high in the two-channel mix" severity failure;
        end procedure;

        procedure check_noise is
            variable previous_sample : std_logic_vector(audio_sample'range);
            variable previous_edge, transitions : natural := 0;
            variable shortest : positive := sample_clocks;
            variable longest : positive := 1;
            variable interval : positive;
        begin
            for tick in 1 to sample_clocks loop
                wait until falling_edge(clk);
                assert audio_sample = "00000" or audio_sample = "01100"
                    report "Noise had an unexpected volume" severity failure;
                if tick > 1 and audio_sample /= previous_sample then
                    if transitions > 0 then
                        interval := tick - previous_edge;
                        if interval < shortest then
                            shortest := interval;
                        end if;
                        if interval > longest then
                            longest := interval;
                        end if;
                    end if;
                    previous_edge := tick;
                    transitions := transitions + 1;
                end if;
                previous_sample := audio_sample;
            end loop;
            assert transitions >= 5 and longest > shortest + scanline_clocks
                report "Noise did not show irregular transitions" severity failure;
        end procedure;

        procedure restart_and_check_silence is
        begin
            reset <= '1';
            wait for 2 us;
            check_silence("Held reset", 64);
            reset <= '0';
            check_silence("Restart", 64);
        end procedure;

    begin
        wait for 20 us;
        reset <= '0';
        wait until rising_edge(vsync);
        select_input("11111");
        check_silence("Startup");

        -- Active-low joystick bits are right, left, down, up, fire.
        select_input("10111");
        check_tone("Channel 0", 12, 32);
        select_input("01111");
        check_tone("Channel 1", 12, 21);
        select_input("11101");
        check_mix;
        select_input("10110");
        check_tone("Channel 0 with fire held", 3, 32);
        select_input("11011");
        check_noise;
        select_input("11111");
        check_silence("Released directions");

        select_input("11101");
        wait until falling_edge(clk) and audio_sample = "11000";
        restart_and_check_silence;
        select_input("11101");
        check_mix;

        select_input("10111");
        wait until falling_edge(clk) and audio_sample = "01100";
        joystick <= "11111";
        restart_and_check_silence;
        select_input("11111");
        check_silence("Restarted cartridge");

        report "PASS: TIA Audio Check cartridge produced both tones, a mix, quieter fire, noise, and expected audio on release and reset";
        complete <= true;
        wait;
    end process;

    process is
    begin
        wait for 200 ms;
        assert complete report "Timed out waiting for the audio diagnostic" severity failure;
        wait;
    end process;
end architecture;
