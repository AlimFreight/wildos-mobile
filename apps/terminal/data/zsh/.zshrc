# Terminal points ZDOTDIR here; the person's own ~/.zshrc is read in turn.

PROMPT='%F{green}%n@%m%F{8}:%F{15}%~%F{8}%# %f'
HISTFILE=~/.zsh_history
HISTSIZE=5000
SAVEHIST=20000
setopt inc_append_history hist_ignore_dups hist_ignore_space
alias ls='ls --color=auto'

[ -f ~/.zshrc ] && . ~/.zshrc

__wild_prompt() {
    print -n "\e]7;file://${HOST}${PWD}\a"
    local last=${$(fc -ln -1 2>/dev/null)//[$'\001'-$'\037']/}
    print -rn -- $'\e]777;wild-cmd;'"$HISTCMD $last"$'\a'
}
autoload -Uz add-zsh-hook
add-zsh-hook precmd __wild_prompt
