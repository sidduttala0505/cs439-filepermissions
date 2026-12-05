// one line of /etc/passwd
struct user {
    char name[32];
    char salt[16];
    char hash[32];
    int uid;
    int gid;
    char home[64];
    char program[64];
};

int main(void) {
    char name[32], pw[32];
    struct user u;
    for (int i = 0; i < 3; i++) {
        read_line("login: ", name, 1);
        read_line("password: ", pw, 0); 
        if (find_user(name, &u) && check(&u, pw)) {
            chdir(u.home);
            if (setgid(u.gid) || setuid(u.uid))
                return 1;
            char *argv[] = {u.program, 0};
            execv(u.program, argv);
        }
        sleep(1);
        printf("Login incorrect\n");
    }
    return 1;
}
