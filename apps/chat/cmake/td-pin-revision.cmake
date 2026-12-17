# Run by tdlib.cmake on the unpacked source: TDLib asks Git for its own
# revision, and in an unpacked archive Git would answer with whatever
# repository the build directory happens to sit in, so two builds of the
# same source could differ. Name the pinned commit instead.
file(READ CMakeLists.txt _text)
string(REPLACE "get_git_head_revision(TD_GIT_REFSPEC TD_GIT_COMMIT_HASH)"
               "set(TD_GIT_COMMIT_HASH \"${TD_COMMIT}\")" _text "${_text}")
file(WRITE CMakeLists.txt "${_text}")
