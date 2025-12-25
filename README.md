# Chat App in C

* Multi-user chat system where each user maintains individual conversation histories with other users, plus the ability to broadcast messages to everyone.

* custom immediate-mode UI library from scratch—basically drawing pixels directly to the screen and using that as the foundation for the entire interface.

* event-driven I/O multiplexing abstraction layer (completion ports in windows and epoll for linux) I only tested the windows version though 

<p align="center">
  <img src="./Images/ui1.png"
       width="100%" 
       style="border-radius: 30px;"/>
</p>

## Dependencies

* **GLFW** - handles windowing and input
* **stb_ds** - basic dynamic arrays and hashmaps
* **stb_truetype** - loading TTF fonts 
* **cJSON** - json parsing 