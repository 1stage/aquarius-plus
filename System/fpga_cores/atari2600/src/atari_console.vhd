-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.joystick_rom.all;

entity atari_console is
    port (
        clk : in std_logic;
        reset : in std_logic;
        joystick : in std_logic_vector(4 downto 0);
        sram_active : in std_logic;
        sram_mirror : in std_logic;
        sram_address : out std_logic_vector(11 downto 0);
        sram_data : in std_logic_vector(7 downto 0);
        color_index : out std_logic_vector(6 downto 0);
        hblank : out std_logic;
        vblank : out std_logic;
        vsync : out std_logic
    );
end entity;

architecture rtl of atari_console is
    signal core_reset : std_logic := '1';
    signal cpu_enable : std_logic;
    signal cpu_address : std_logic_vector(12 downto 0);
    signal port_a, port_b : std_logic_vector(7 downto 0);
    signal rom_data : std_logic_vector(7 downto 0);
begin
    process (clk) is
    begin
        if rising_edge(clk) then
            if cpu_enable = '1' then
                core_reset <= reset;
            end if;
            if sram_active = '1' then
                rom_data <= sram_data;
            else
                rom_data <= cartridge(to_integer(unsigned(cpu_address(11 downto 0))));
            end if;
        end if;
    end process;

    sram_address <= ('0' & cpu_address(10 downto 0)) when sram_mirror = '1' else cpu_address(11 downto 0);

    port_a <= joystick(4 downto 1) & "1111";
    port_b <= x"3F";  -- Both difficulty switches B, color, Select and Reset released.

    console : entity work.A2601
        port map (
            clk => clk, vid_clk => clk, rst => core_reset, pause => '0',
            a => cpu_address, cart_data => rom_data, pa => port_a, pb => port_b,
            inpt0 => '1', inpt1 => '1', inpt2 => '1', inpt3 => '1',
            inpt4 => joystick(0), inpt5 => '1', inpt03_chg => open,
            colu => color_index, hblank => hblank, vblank => vblank, vsyn => vsync,
            hsyn => open, csyn => open, rgbx2 => open,
            au0 => open, au1 => open, av0 => open, av1 => open,
            ph0_out => open, ph0_en_out => cpu_enable, ph2_out => open, ph2_en_out => open,
            pal => '0', decomb => '0'
        );
end architecture;
