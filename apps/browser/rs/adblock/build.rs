// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
//
// SPDX-License-Identifier: GPL-2.0-or-later

fn main() {
    cxx_build::bridge("src/adblock.rs").compile("wild-browser-adblock");
    println!("cargo:rerun-if-changed=src/adblock.rs");
}
