-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use std.textio.all;

entity raster_tb is
    generic (cart_file : string := "playfield-timing-check.hex");
end entity;

architecture sim of raster_tb is
    type rom_t is array (0 to 4095) of std_logic_vector(7 downto 0);

    function hex_digit(digit : character) return natural is
    begin
        case digit is
            when '0' to '9' => return character'pos(digit) - character'pos('0');
            when 'A' to 'F' => return character'pos(digit) - character'pos('A') + 10;
            when others =>
                assert false report "Invalid hex digit in the raster diagnostic cartridge" severity failure;
                return 0;
        end case;
    end function;

    impure function load_rom return rom_t is
        file image : text open read_mode is cart_file;
        variable row : line;
        variable data : rom_t;
    begin
        for address in data'range loop
            assert not endfile(image) report "Expected a 4 KiB raster diagnostic cartridge" severity failure;
            readline(image, row);
            assert row'length >= 2 report "Expected a hex byte in the raster diagnostic cartridge" severity failure;
            data(address) := std_logic_vector(to_unsigned(16 * hex_digit(row(1)) + hex_digit(row(2)), 8));
        end loop;
        assert endfile(image) report "Unexpected extra bytes in the raster diagnostic cartridge" severity failure;
        assert data(0) = x"78" and data(1) = x"D8"
            report "Unexpected raster diagnostic cartridge data" severity failure;
        return data;
    end function;

    constant cartridge : rom_t := load_rom;
    constant active_width : natural := 160;
    constant active_height : natural := 192;
    constant band_height : natural := 48;
    constant frame_clocks : natural := 262 * 228;
    constant field_color : std_logic_vector(6 downto 0) := "1001111"; -- $9E >> 1

    signal clk : std_logic := '0';
    signal complete : boolean := false;
    signal reset : std_logic := '1';
    signal address : std_logic_vector(14 downto 0);
    signal data : std_logic_vector(7 downto 0);
    signal color : std_logic_vector(6 downto 0);
    signal hblank, vblank, vsync : std_logic;

    function foreground(x, y : natural) return boolean is
        constant band : natural := y / band_height;
        -- This fixture matches the Windows/Stella bar layout after adding one
        -- pixel to the FPGA HBLANK-relative X. Pin the current FPGA origin;
        -- the result does not establish an offset for all content.
        constant reference_x : natural := x + 1;
    begin
        return (reference_x >= 96 and reference_x <= 127) or
               (band < 3 and reference_x >= 16 + 12 * band and reference_x <= 47);
    end function;
begin
    clk <= not clk after 140 ns when not complete else '0';
    reset <= '0' after 20 us;
    data <= cartridge(to_integer(unsigned(address(11 downto 0)))) after 25 ns
        when not is_x(address) else x"00";
    console : entity work.atari_console
        port map (
            clk => clk, reset => reset, pause => '0', joystick => "11111",
            console_switches => x"3F", sram_active => '1', cart_mode => x"0", cart_slot => '0',
            cart_last_bank => x"1",
            sram_address => address, sram_data => data, color_index => color,
            sram_read_ram => open, ram_write => open, ram_write_slot => open,
            ram_write_address => open, ram_write_data => open,
            hblank => hblank, vblank => vblank, vsync => vsync, audio_sample => open
        );

    process is
        variable last_hblank : std_logic := '1';
        variable last_vsync : std_logic := '0';
        variable frame, clocks, x, y : natural := 0;
        variable active : boolean := false;
        variable expected : std_logic_vector(color'range);
    begin
        -- Sample the full unblanked lines that the FPGA framebuffer captures.
        wait until falling_edge(clk);
        clocks := clocks + 1;
        if last_vsync = '0' and vsync = '1' then
            if frame > 0 then
                assert y = active_height report "Unexpected number of active raster lines" severity failure;
            end if;
            if frame > 1 then
                assert clocks = frame_clocks report "Expected 262 scanlines of 228 clocks" severity failure;
            end if;
            if frame = 4 then
                report "PASS: FPGA playfield raster 160x192, four 48-line bands, all edges and 262-line cadence";
                complete <= true;
                wait;
            end if;
            frame := frame + 1;
            clocks := 0;
            y := 0;
            active := false;
        elsif frame > 0 then
            if last_hblank = '1' and hblank = '0' and vblank = '0' then
                active := true;
                x := 0;
            end if;
            if active and hblank = '0' and vblank = '0' then
                expected := "0000000";
                if foreground(x, y) then
                    expected := field_color;
                end if;
                assert color = expected
                    report "Unexpected raster pixel at x=" & natural'image(x) & ", y=" & natural'image(y)
                    severity failure;
                x := x + 1;
            elsif active then
                assert x = active_width report "Expected a full 160-clock raster line" severity failure;
                y := y + 1;
                active := false;
            end if;
        end if;
        last_hblank := hblank;
        last_vsync := vsync;
    end process;

    process is
    begin
        wait for 100 ms;
        assert complete report "Expected four complete raster diagnostic frames" severity failure;
        wait;
    end process;
end architecture;
