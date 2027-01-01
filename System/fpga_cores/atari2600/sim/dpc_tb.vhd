-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dpc_tb is
end entity;

architecture sim of dpc_tb is
    signal clk : std_logic := '0';
    signal complete : boolean := false;
    signal reset : std_logic := '1';
    signal pause, cpu_cycle : std_logic := '0';
    signal cpu_read : std_logic := '1';
    signal address : std_logic_vector(12 downto 0) := (others => '0');
    signal write_data, read_data, display_data : std_logic_vector(7 downto 0);
    signal register_read, display_read : std_logic;
    signal display_address, rom_address : std_logic_vector(14 downto 0);
begin
    clk <= not clk after 140 ns when not complete else '0';
    display_data <= display_address(7 downto 0) xor ("00000" & display_address(10 downto 8));
    unit : entity work.atari_dpc
        port map (clk, reset, pause, cpu_cycle, cpu_read, address, write_data, display_data,
                  register_read, display_read, display_address, read_data);
    banking : entity work.atari_cart_map
        port map (clk, reset, cpu_cycle, cpu_read, x"F", x"4", address, write_data,
                  rom_address, open, open, open);

    process is
        procedure cycle(a : natural; reading : std_logic; data : natural := 0) is
        begin
            wait until falling_edge(clk);
            address <= std_logic_vector(to_unsigned(a, address'length));
            write_data <= std_logic_vector(to_unsigned(data, 8));
            cpu_read <= reading;
            cpu_cycle <= '1';
            wait for 100 ns;
        end procedure;

        procedure finish_cycle is
        begin
            wait until rising_edge(clk);
            cpu_cycle <= '0';
        end procedure;

        procedure write_reg(a, data : natural) is
        begin
            cycle(a, '0', data);
            assert register_read = '0' and display_read = '0' severity failure;
            finish_cycle;
        end procedure;

        procedure read_reg(a, data : natural; display_at : natural := 0) is
        begin
            cycle(a, '1');
            assert register_read = '1' and unsigned(read_data) = data
                report "Incorrect DPC register value at " & natural'image(a) &
                       ": expected " & natural'image(data) & ", got " & natural'image(to_integer(unsigned(read_data)))
                severity failure;
            if display_at /= 0 then
                assert display_read = '1' and unsigned(display_address) = display_at
                    report "Incorrect display ROM address" severity failure;
            else
                assert display_read = '0' severity failure;
            end if;
            finish_cycle;
        end procedure;

        procedure wait_ticks(ticks : positive) is
        begin
            for edge in 1 to ticks loop
                wait until rising_edge(clk);
            end loop;
        end procedure;
    begin
        wait_ticks(3);
        reset <= '0';
        cycle(16#1FFC#, '1');
        assert rom_address = "001" & x"FFC" and register_read = '0' severity failure;
        finish_cycle;
        cycle(16#1FF8#, '1');
        assert rom_address = "000" & x"FF8" severity failure;
        finish_cycle;
        cycle(16#1100#, '1');
        assert rom_address = "000" & x"100" severity failure;
        finish_cycle;
        write_reg(16#1FF9#, 0);
        cycle(16#1100#, '1');
        assert rom_address = "001" & x"100" severity failure;
        finish_cycle;

        for index in 0 to 7 loop
            write_reg(16#1040# + index, 2);
            write_reg(16#1048# + index, 1);
            write_reg(16#1050# + index, 2);
            write_reg(16#1058# + index, 7);
            read_reg(16#1010# + index, 253, 16#20FD#);
        end loop;
        -- Index 0 is independent of the last other fetcher. Count 1 clears its flag.
        read_reg(16#1038#, 0);
        read_reg(16#1008#, 255, 16#20FF#);
        read_reg(16#1008#, 1, 16#2100#);
        write_reg(16#1050#, 0);
        write_reg(16#1058#, 0);
        read_reg(16#1008#, 248, 16#27FF#);
        read_reg(16#1008#, 0, 16#2000#);
        read_reg(16#1018#, 0);
        write_reg(16#1070#, 0);
        read_reg(16#1000#, 3);
        read_reg(16#1000#, 7);
        write_reg(16#1077#, 0);
        read_reg(16#1000#, 3);

        reset <= '1';
        wait_ticks(4);
        reset <= '0';
        pause <= '1';
        for index in 5 to 7 loop
            write_reg(16#1040# + index, 1);
            write_reg(16#1048# + index, 0);
            write_reg(16#1058# + index, 16);
            write_reg(16#1050# + index, 240); -- Music mode reloads the top value.
        end loop;
        read_reg(16#1004#, 0);
        wait_ticks(358);
        read_reg(16#1004#, 0);
        pause <= '0';
        -- No CPU activity. The oscillator goes from 1 to 0, then reloads 1.
        wait_ticks(360);
        read_reg(16#1004#, 15);
        wait_ticks(179);
        read_reg(16#1004#, 0);
        wait_ticks(179);
        read_reg(16#1004#, 15);
        reset <= '1';
        wait_ticks(4);
        reset <= '0';
        read_reg(16#1004#, 0);
        read_reg(16#1008#, 248, 16#27FF#);
        report "PASS: DPC bank selection, eight fetchers, display limits, random reseed, and independent music clock";
        complete <= true;
        wait;
    end process;
end architecture;
