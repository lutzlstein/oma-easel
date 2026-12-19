use cxx_qt::{CxxQtType, Threading};
use std::{collections::BTreeMap, pin::Pin};

#[cxx_qt::bridge]
mod ffi {
    extern "RustQt" {
        #[qobject]
        #[qproperty(i32, revision)]
        type Composition = super::CompositionRust;

        #[qinvokable]
        fn stage(self: Pin<&mut Composition>, display: i32, artwork: i32);
        #[qinvokable]
        fn apply(self: Pin<&mut Composition>);
        #[qinvokable]
        fn revert(self: Pin<&mut Composition>);
        #[qinvokable]
        fn artwork(self: &Composition, display: i32) -> i32;
    }

    impl cxx_qt::Threading for Composition {}
}

#[derive(Default)]
pub struct CompositionRust {
    revision: i32,
    applying: bool,
    staged: BTreeMap<i32, i32>,
    applied: BTreeMap<i32, i32>,
}

impl ffi::Composition {
    fn stage(mut self: Pin<&mut Self>, display: i32, artwork: i32) {
        self.as_mut().rust_mut().staged.insert(display, artwork);
    }

    fn revert(mut self: Pin<&mut Self>) {
        let snapshot = self.applied.clone();
        self.as_mut().rust_mut().staged = snapshot;
    }

    fn artwork(&self, display: i32) -> i32 {
        self.staged.get(&display).copied().unwrap_or(-1)
    }

    fn apply(mut self: Pin<&mut Self>) {
        if self.applying {
            return;
        }
        self.as_mut().rust_mut().applying = true;
        let snapshot = self.staged.clone();
        let qt = self.qt_thread();
        std::thread::spawn(move || {
            let _ = qt.queue(move |mut object| {
                object.as_mut().rust_mut().applied = snapshot;
                object.as_mut().rust_mut().applying = false;
                let next = object.revision + 1;
                object.set_revision(next);
            });
        });
    }
}
