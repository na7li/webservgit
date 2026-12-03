NAME    = webserv
CC      = c++
CFLAGS  = -Wall -Wextra -Werror -std=c++98

SRCDIR  = src
OBJDIR  = obj
INCDIR  = headers

INC     = -I$(INCDIR)

SRC     = $(SRCDIR)/main.cpp \
          $(SRCDIR)/Server.cpp \
          $(SRCDIR)/Connection.cpp \
          $(SRCDIR)/HttpRequest.cpp \
          $(SRCDIR)/ConfigParser.cpp \
          $(SRCDIR)/ServerConfig.cpp \
          $(SRCDIR)/Location.cpp \
          $(SRCDIR)/Response.cpp \
          $(SRCDIR)/Cgi.cpp
OBJ     = $(addprefix $(OBJDIR)/, $(notdir $(SRC:.cpp=.o)))
DEP     = $(OBJ:.o=.d)

all: $(NAME)

$(NAME): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $(NAME)

$(OBJDIR)/%.o: $(SRCDIR)/%.cpp
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP $(INC) -c $< -o $@

clean:
	rm -rf $(OBJDIR)

fclean: clean
	rm -f $(NAME)

re: fclean all

-include $(DEP)

.PHONY: all clean fclean re
